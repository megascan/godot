/**************************************************************************/
/*  test_multimesh_visible_instances.cpp                                  */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_multimesh_visible_instances)

#include "core/math/math_funcs.h"
#include "core/templates/local_vector.h"
#include "servers/rendering/storage/mesh_storage.h"

namespace TestMultiMeshVisibleInstances {

constexpr int DIRTY_REGION_SIZE = 512;
constexpr uint32_t INDIRECT_COMMAND_STRIDE = 5;

struct MockMultiMesh {
	int instances = 0;
	int visible_instances = -1;
	bool indirect = false;
	uint32_t surface_count = 0;
	bool dirty = false;
	bool aabb_dirty = false;

	LocalVector<float> data_cache;
	LocalVector<float> gpu_buffer;
	LocalVector<bool> dirty_regions;
	uint32_t dirty_region_count = 0;
	LocalVector<uint32_t> command_buffer;
	uint32_t upload_count = 0;

	void allocate(int p_instances, bool p_indirect = false, uint32_t p_surface_count = 1, bool p_create_data_cache = true) {
		instances = p_instances;
		visible_instances = -1;
		indirect = p_indirect;
		surface_count = p_surface_count;
		dirty = false;
		aabb_dirty = false;
		upload_count = 0;

		gpu_buffer.resize_initialized(instances);
		if (p_create_data_cache && instances > 0) {
			data_cache.resize_initialized(instances);
			uint32_t region_count = Math::division_round_up(instances, DIRTY_REGION_SIZE);
			dirty_regions.resize_initialized(region_count);
		} else {
			data_cache.clear();
			dirty_regions.clear();
		}
		dirty_region_count = 0;

		if (indirect && surface_count > 0) {
			command_buffer.resize_initialized(surface_count * INDIRECT_COMMAND_STRIDE);
			for (uint32_t i = 0; i < surface_count; i++) {
				command_buffer[i * INDIRECT_COMMAND_STRIDE] = 36; // vertex/index count
			}
		} else {
			command_buffer.clear();
		}
	}

	void mark_dirty(int p_index) {
		uint32_t region_index = p_index / DIRTY_REGION_SIZE;
		REQUIRE(region_index < dirty_regions.size());
		if (!dirty_regions[region_index]) {
			dirty_regions[region_index] = true;
			dirty_region_count++;
		}
		aabb_dirty = true;
		dirty = true;
	}

	void set_instance_value(int p_index, float p_value) {
		REQUIRE(p_index >= 0);
		REQUIRE(p_index < instances);
		data_cache[p_index] = p_value;
		mark_dirty(p_index);
	}

	void set_visible_instances(int p_visible) {
		REQUIRE(p_visible >= -1);
		REQUIRE(p_visible <= instances);
		if (visible_instances == p_visible) {
			return;
		}

		int resolved_visible = RendererMeshStorage::multimesh_resolve_visible_instances(p_visible, instances);

		if (!data_cache.is_empty()) {
			aabb_dirty = true;
			dirty = true;
			RendererMeshStorage::multimesh_mark_newly_visible_dirty(visible_instances, p_visible, instances, [&](int p_index) {
				mark_dirty(p_index);
			});
		}

		visible_instances = p_visible;

		if (indirect && surface_count > 0) {
			uint32_t visible_count = resolved_visible;
			for (uint32_t i = 0; i < surface_count; i++) {
				command_buffer[i * INDIRECT_COMMAND_STRIDE + 1] = visible_count;
			}
		}
	}

	void update_dirty() {
		if (!dirty) {
			return;
		}
		if (!data_cache.is_empty() && dirty_region_count > 0) {
			uint32_t resolved_visible = RendererMeshStorage::multimesh_resolve_visible_instances(visible_instances, instances);
			uint32_t visible_region_count = resolved_visible == 0 ? 0 : Math::division_round_up(resolved_visible, (uint32_t)DIRTY_REGION_SIZE);

			for (uint32_t r = 0; r < visible_region_count; r++) {
				if (dirty_regions[r]) {
					uint32_t start = r * DIRTY_REGION_SIZE;
					uint32_t end = MIN(start + DIRTY_REGION_SIZE, (uint32_t)instances);
					for (uint32_t i = start; i < end; i++) {
						gpu_buffer[i] = data_cache[i];
					}
					upload_count++;
				}
			}

			for (uint32_t r = 0; r < dirty_regions.size(); r++) {
				dirty_regions[r] = false;
			}
			dirty_region_count = 0;
		}
		aabb_dirty = false;
		dirty = false;
	}
};

TEST_CASE("[MultiMesh] Reset visible_instances to -1 uploads hidden dirty regions across 512-instance boundaries") {
	MockMultiMesh mm;
	mm.allocate(1536); // 3 dirty regions: [0..511], [512..1023], [1024..1535].

	// Initial population and flush while all instances are visible.
	for (int i = 0; i < 1536; i++) {
		mm.set_instance_value(i, 1.0f);
	}
	mm.update_dirty();
	CHECK_EQ(mm.gpu_buffer[0], 1.0f);
	CHECK_EQ(mm.gpu_buffer[512], 1.0f);
	CHECK_EQ(mm.gpu_buffer[1023], 1.0f);
	CHECK_EQ(mm.gpu_buffer[1535], 1.0f);

	// Hide regions 1 and 2, leaving only region 0 visible.
	mm.set_visible_instances(512);
	mm.update_dirty();

	// Modify hidden instances in regions 1 and 2, then flush (dirty flags are cleared without uploading hidden regions).
	mm.set_instance_value(512, 2.0f);
	mm.set_instance_value(1023, 2.5f);
	mm.set_instance_value(1535, 3.0f);
	mm.update_dirty();

	CHECK_EQ(mm.dirty_region_count, 0u);
	CHECK_EQ(mm.gpu_buffer[512], 1.0f);
	CHECK_EQ(mm.gpu_buffer[1023], 1.0f);
	CHECK_EQ(mm.gpu_buffer[1535], 1.0f);

	// Reset visible_instances to -1: newly uncovered regions 1 and 2 must be marked dirty and uploaded.
	uint32_t uploads_before = mm.upload_count;
	mm.set_visible_instances(-1);
	CHECK_EQ(mm.visible_instances, -1);
	CHECK_FALSE(mm.dirty_regions[0]);
	CHECK(mm.dirty_regions[1]);
	CHECK(mm.dirty_regions[2]);
	CHECK_EQ(mm.dirty_region_count, 2u);

	mm.update_dirty();
	CHECK_EQ(mm.upload_count, uploads_before + 2u);
	CHECK_EQ(mm.gpu_buffer[512], 2.0f);
	CHECK_EQ(mm.gpu_buffer[1023], 2.5f);
	CHECK_EQ(mm.gpu_buffer[1535], 3.0f);
}

TEST_CASE("[MultiMesh] Reset visible_instances from 0 to -1 and zero-instance resets") {
	SUBCASE("Reset from 0 visible instances to -1 uploads all regions") {
		MockMultiMesh mm;
		mm.allocate(1024); // 2 dirty regions.

		mm.set_visible_instances(0);
		mm.update_dirty();

		mm.set_instance_value(0, 4.0f);
		mm.set_instance_value(1023, 5.0f);
		mm.update_dirty();

		CHECK_EQ(mm.gpu_buffer[0], 0.0f);
		CHECK_EQ(mm.gpu_buffer[1023], 0.0f);

		mm.set_visible_instances(-1);
		CHECK_EQ(mm.dirty_region_count, 2u);
		mm.update_dirty();

		CHECK_EQ(mm.gpu_buffer[0], 4.0f);
		CHECK_EQ(mm.gpu_buffer[1023], 5.0f);
	}

	SUBCASE("Zero-instance MultiMesh resolves visible count to 0 on -1 reset") {
		MockMultiMesh mm;
		mm.allocate(0, true, 2, false);

		mm.set_visible_instances(0);
		CHECK_EQ(mm.command_buffer[1], 0u);
		CHECK_EQ(mm.command_buffer[INDIRECT_COMMAND_STRIDE + 1], 0u);

		mm.set_visible_instances(-1);
		CHECK_EQ(mm.visible_instances, -1);
		CHECK_EQ(mm.dirty_region_count, 0u);
		CHECK_EQ(mm.command_buffer[1], 0u);
		CHECK_EQ(mm.command_buffer[INDIRECT_COMMAND_STRIDE + 1], 0u);
	}
}

TEST_CASE("[MultiMesh] Visibility reduction and equivalent full-visibility transitions skip redundant uploads") {
	MockMultiMesh mm;
	mm.allocate(1024);

	for (int i = 0; i < 1024; i++) {
		mm.set_instance_value(i, 1.0f);
	}
	mm.update_dirty();
	uint32_t uploads_after_init = mm.upload_count;

	// Transition between -1 and instances (1024): effective visible count unchanged, zero regions marked dirty.
	mm.set_visible_instances(1024);
	CHECK_EQ(mm.dirty_region_count, 0u);
	mm.update_dirty();
	CHECK_EQ(mm.upload_count, uploads_after_init);

	mm.set_visible_instances(-1);
	CHECK_EQ(mm.dirty_region_count, 0u);
	mm.update_dirty();
	CHECK_EQ(mm.upload_count, uploads_after_init);

	// Reducing visibility from -1 to 512 and then to 256 must not mark any regions dirty or trigger uploads.
	mm.set_visible_instances(512);
	CHECK_EQ(mm.dirty_region_count, 0u);
	mm.update_dirty();
	CHECK_EQ(mm.upload_count, uploads_after_init);

	mm.set_visible_instances(256);
	CHECK_EQ(mm.dirty_region_count, 0u);
	mm.update_dirty();
	CHECK_EQ(mm.upload_count, uploads_after_init);
}

TEST_CASE("[MultiMesh] Indirect command buffer writes resolved uint32_t instanceCount on -1 reset") {
	SUBCASE("With data_cache populated") {
		MockMultiMesh mm;
		mm.allocate(1024, true, 2, true);

		mm.set_visible_instances(128);
		CHECK_EQ(mm.command_buffer[1], 128u);
		CHECK_EQ(mm.command_buffer[INDIRECT_COMMAND_STRIDE + 1], 128u);

		mm.set_visible_instances(-1);
		CHECK_EQ(mm.visible_instances, -1);
		CHECK_NE(mm.command_buffer[1], 0xFFFFFFFFu);
		CHECK_EQ(mm.command_buffer[1], 1024u);
		CHECK_EQ(mm.command_buffer[INDIRECT_COMMAND_STRIDE + 1], 1024u);
	}

	SUBCASE("With empty data_cache (direct GPU buffer uploads)") {
		MockMultiMesh mm;
		mm.allocate(768, true, 2, false);

		mm.set_visible_instances(64);
		CHECK_EQ(mm.command_buffer[1], 64u);
		CHECK_EQ(mm.command_buffer[INDIRECT_COMMAND_STRIDE + 1], 64u);

		mm.set_visible_instances(-1);
		CHECK_EQ(mm.visible_instances, -1);
		CHECK_EQ(mm.dirty_region_count, 0u);
		CHECK_NE(mm.command_buffer[1], 0xFFFFFFFFu);
		CHECK_EQ(mm.command_buffer[1], 768u);
		CHECK_EQ(mm.command_buffer[INDIRECT_COMMAND_STRIDE + 1], 768u);
	}
}

} // namespace TestMultiMeshVisibleInstances

/**************************************************************************/
/*  test_render_forward_clustered.cpp                                     */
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

TEST_FORCE_LINK(test_render_forward_clustered)

#ifdef FORWARD_RD_ENABLED

#include "servers/rendering/renderer_rd/forward_clustered/render_forward_clustered.h"

namespace RendererSceneRenderImplementation {

struct RenderForwardClusteredTestHelper {
	using PassMode = RenderForwardClustered::PassMode;
	using SurfaceCache = RenderForwardClustered::GeometryInstanceSurfaceDataCache;
	using GeometryInstance = RenderForwardClustered::GeometryInstanceForwardClustered;
	using RenderList = RenderForwardClustered::RenderList;
	using RenderElementInfo = RenderForwardClustered::RenderElementInfo;

	static constexpr uint32_t MULTIMESH_FLAG = RenderForwardClustered::INSTANCE_DATA_FLAG_MULTIMESH;

	static bool is_shadow_pass_mode(PassMode p_mode) {
		return RenderForwardClustered::_is_shadow_pass_mode(p_mode);
	}

	static uint32_t compute_depth_layer(PassMode p_mode, const RenderSceneDataRD &p_scene_data, GeometryInstance &p_inst) {
		Plane near_plane = Plane(-p_scene_data.cam_transform.basis.get_column(Vector3::AXIS_Z), p_scene_data.cam_transform.origin);
		near_plane.d += p_scene_data.cam_projection.get_z_near();
		float z_max = p_scene_data.cam_projection.get_z_far() - p_scene_data.cam_projection.get_z_near();
		return RenderForwardClustered::_compute_instance_depth_layer(is_shadow_pass_mode(p_mode), &p_scene_data, near_plane, z_max, &p_inst);
	}

	// Mirrors the repeat-merging logic in RenderForwardClustered::_fill_instance_data().
	static uint32_t count_draw_calls(const RenderList &p_rl, uint32_t p_offset, uint32_t p_count, LocalVector<uint32_t> *r_repeats = nullptr) {
		if (r_repeats) {
			r_repeats->resize(p_count);
		}
		uint32_t draw_calls = 0;
		uint32_t repeats = 0;
		SurfaceCache *prev_surface = nullptr;

		for (uint32_t i = 0; i < p_count; i++) {
			SurfaceCache *surface = p_rl.elements[p_offset + i];
			GeometryInstance *inst = surface->owner;

			const bool cant_repeat = (inst->flags_cache & RenderForwardClustered::INSTANCE_DATA_FLAG_MULTIMESH) || inst->mesh_instance.is_valid();

			if (prev_surface != nullptr && !cant_repeat &&
					prev_surface->sort.sort_key1 == surface->sort.sort_key1 &&
					prev_surface->sort.sort_key2 == surface->sort.sort_key2 &&
					prev_surface->uses_lightmap_specular == surface->uses_lightmap_specular &&
					inst->mirror == prev_surface->owner->mirror &&
					repeats < RenderElementInfo::MAX_REPEATS) {
				repeats++;
			} else {
				if (repeats > 0 && r_repeats) {
					for (uint32_t j = 1; j <= repeats; j++) {
						(*r_repeats)[i - j] = j;
					}
				}
				repeats = 1;
				draw_calls++;
			}

			if (cant_repeat) {
				prev_surface = nullptr;
			} else {
				prev_surface = surface;
			}
		}

		if (repeats > 0 && r_repeats) {
			for (uint32_t j = 1; j <= repeats; j++) {
				(*r_repeats)[p_count - j] = j;
			}
		}

		return draw_calls;
	}

	static void init_identical_surface(SurfaceCache &r_surf, GeometryInstance &r_inst, uint32_t p_lod_index, uint32_t p_initial_depth_layer) {
		r_surf.sort.sort_key1 = 0;
		r_surf.sort.sort_key2 = 0;
		r_surf.sort.lod_index = p_lod_index;
		r_surf.sort.depth_layer = p_initial_depth_layer;
		r_surf.sort.surface_index = 0;
		r_surf.sort.geometry_id = 42;
		r_surf.sort.material_id_hi = 1;
		r_surf.sort.material_id_lo = 7;
		r_surf.sort.shader_id = 3;
		r_surf.sort.priority = 0;
		r_surf.flags = SurfaceCache::FLAG_PASS_OPAQUE | SurfaceCache::FLAG_PASS_DEPTH | SurfaceCache::FLAG_PASS_SHADOW;
		r_surf.uses_lightmap_specular = false;
		r_surf.owner = &r_inst;
	}
};

} // namespace RendererSceneRenderImplementation

namespace TestRenderForwardClustered {

using Helper = RendererSceneRenderImplementation::RenderForwardClusteredTestHelper;
using PassMode = Helper::PassMode;
using SurfaceCache = Helper::SurfaceCache;
using GeometryInstance = Helper::GeometryInstance;
using RenderList = Helper::RenderList;
using RenderElementInfo = Helper::RenderElementInfo;

TEST_CASE("[RenderForwardClustered] Shadow pass mode detection") {
	CHECK(Helper::is_shadow_pass_mode(PassMode::PASS_MODE_SHADOW));
	CHECK(Helper::is_shadow_pass_mode(PassMode::PASS_MODE_SHADOW_DP));

	CHECK_FALSE(Helper::is_shadow_pass_mode(PassMode::PASS_MODE_COLOR));
	CHECK_FALSE(Helper::is_shadow_pass_mode(PassMode::PASS_MODE_DEPTH));
	CHECK_FALSE(Helper::is_shadow_pass_mode(PassMode::PASS_MODE_DEPTH_NORMAL_ROUGHNESS));
	CHECK_FALSE(Helper::is_shadow_pass_mode(PassMode::PASS_MODE_DEPTH_NORMAL_ROUGHNESS_VOXEL_GI));
	CHECK_FALSE(Helper::is_shadow_pass_mode(PassMode::PASS_MODE_DEPTH_MATERIAL));
	CHECK_FALSE(Helper::is_shadow_pass_mode(PassMode::PASS_MODE_SDF));
}

TEST_CASE("[RenderForwardClustered] PASS_MODE_COLOR keeps non-zero depth_layer bins") {
	RenderSceneDataRD scene_data;
	scene_data.cam_transform = Transform3D(Basis(), Vector3(0, 0, 0));
	scene_data.cam_projection.set_perspective(70.0f, 1.0f, 0.1f, 100.0f);
	scene_data.cam_orthogonal = false;

	constexpr int INSTANCE_COUNT = 8;
	GeometryInstance instances[INSTANCE_COUNT];
	SurfaceCache surfaces[INSTANCE_COUNT];

	uint32_t distinct_layers = 0;
	uint32_t seen_mask = 0;
	for (int i = 0; i < INSTANCE_COUNT; i++) {
		float dist = 5.0f + i * 12.0f;
		instances[i].transform = Transform3D(Basis(), Vector3(0, 0, -dist));
		instances[i].transformed_aabb = AABB(Vector3(-0.5f, -0.5f, -dist - 0.5f), Vector3(1, 1, 1));
		instances[i].use_aabb_center = false;
		Helper::init_identical_surface(surfaces[i], instances[i], 0, 0);

		uint32_t layer = Helper::compute_depth_layer(PassMode::PASS_MODE_COLOR, scene_data, instances[i]);
		surfaces[i].sort.depth_layer = layer;

		CHECK(instances[i].depth == doctest::Approx(dist));
		if ((seen_mask & (1u << layer)) == 0) {
			seen_mask |= (1u << layer);
			distinct_layers++;
		}
	}

	// Instances spread across [5, 89] with z_far=100 must land in multiple non-zero depth bins.
	CHECK(distinct_layers > 4);
	CHECK(surfaces[INSTANCE_COUNT - 1].sort.depth_layer > 0);
}

TEST_CASE("[RenderForwardClustered] Shadow passes clear stale depth_layer and skip inst->depth") {
	RenderSceneDataRD scene_data;
	scene_data.cam_transform = Transform3D(Basis(), Vector3(0, 0, 0));
	scene_data.cam_projection.set_perspective(70.0f, 1.0f, 0.1f, 100.0f);
	scene_data.cam_orthogonal = false;

	const PassMode shadow_modes[2] = { PassMode::PASS_MODE_SHADOW, PassMode::PASS_MODE_SHADOW_DP };

	for (PassMode mode : shadow_modes) {
		GeometryInstance inst;
		inst.transform = Transform3D(Basis(), Vector3(0, 0, -60.0f));
		inst.transformed_aabb = AABB(Vector3(-0.5f, -0.5f, -60.5f), Vector3(1, 1, 1));
		inst.depth = 123.45f; // Sentinel value from a previous pass.

		SurfaceCache surf;
		Helper::init_identical_surface(surf, inst, 2, 11); // Stale non-zero depth_layer from opaque pass.

		uint32_t layer = Helper::compute_depth_layer(mode, scene_data, inst);
		surf.sort.depth_layer = layer;

		CHECK_EQ(layer, 0u);
		CHECK_EQ(surf.sort.depth_layer, 0u);
		// inst->depth distance calculation must be skipped during shadow passes.
		CHECK(inst.depth == doctest::Approx(123.45f));
		// Clearing depth_layer must not disturb lod_index or RenderElementInfo::value mask.
		CHECK_EQ(surf.sort.lod_index, 2u);
		CHECK_EQ(uint32_t(surf.sort.sort_key1 & 0xFFFu), 2u);
	}
}

TEST_CASE("[RenderForwardClustered] Multi-LOD shadow auto-batching across directional, spot, and omni passes") {
	struct ShadowPassConfig {
		const char *name;
		PassMode pass_mode;
		Projection projection;
		bool cam_orthogonal;
	};

	Projection dir_proj;
	dir_proj.set_orthogonal(-50.0f, 50.0f, -50.0f, 50.0f, 0.0f, 200.0f);

	Projection spot_proj;
	spot_proj.set_perspective(60.0f, 1.0f, 0.1f, 120.0f);

	Projection omni_dp_proj;
	omni_dp_proj.set_perspective(90.0f, 1.0f, 0.1f, 100.0f);

	Projection omni_cube_proj;
	omni_cube_proj.set_perspective(90.0f, 1.0f, 0.1f, 100.0f);

	const ShadowPassConfig configs[] = {
		// _render_shadow_append intentionally keeps cam_orthogonal = false so shadow LOD uses main_cam_transform.
		{ "directional", PassMode::PASS_MODE_SHADOW, dir_proj, false },
		{ "spot", PassMode::PASS_MODE_SHADOW, spot_proj, false },
		{ "omni_dual_paraboloid", PassMode::PASS_MODE_SHADOW_DP, omni_dp_proj, false },
		{ "omni_cubemap", PassMode::PASS_MODE_SHADOW, omni_cube_proj, false },
	};

	constexpr int INSTANCE_COUNT = 16;
	constexpr int LOD_COUNT = 2;

	for (const ShadowPassConfig &cfg : configs) {
		SUBCASE(cfg.name) {
			RenderSceneDataRD scene_data;
			scene_data.cam_transform = Transform3D(Basis(), Vector3(0, 0, 0));
			scene_data.main_cam_transform = Transform3D(Basis(), Vector3(0, 0, 0));
			scene_data.cam_projection = cfg.projection;
			scene_data.cam_orthogonal = cfg.cam_orthogonal;
			scene_data.shadow_pass = true;

			GeometryInstance instances[INSTANCE_COUNT];
			SurfaceCache surfaces[INSTANCE_COUNT];
			RenderList rl_fragmented;
			RenderList rl_shadow;

			for (int i = 0; i < INSTANCE_COUNT; i++) {
				float dist = 4.0f + i * 6.0f;
				instances[i].transform = Transform3D(Basis(), Vector3(0, 0, -dist));
				instances[i].transformed_aabb = AABB(Vector3(-0.5f, -0.5f, -dist - 0.5f), Vector3(1, 1, 1));
				instances[i].mirror = false;
				instances[i].flags_cache = 0;

				// Assign 2 LOD levels interleaved across depth bins so non-zero depth_layer fragments them.
				uint32_t lod = (i < INSTANCE_COUNT / 2) ? 0u : 1u;
				uint32_t stale_layer = Helper::compute_depth_layer(PassMode::PASS_MODE_COLOR, scene_data, instances[i]);
				Helper::init_identical_surface(surfaces[i], instances[i], lod, stale_layer);
				rl_fragmented.add_element(&surfaces[i]);
			}

			// Baseline: with stale opaque depth_layer bins still set, SortByKey fragments instances into many draw calls.
			rl_fragmented.sort_by_key_range(0, rl_fragmented.elements.size());
			uint32_t fragmented_draw_calls = Helper::count_draw_calls(rl_fragmented, 0, rl_fragmented.elements.size());
			CHECK(fragmented_draw_calls > LOD_COUNT);

			// Shadow pass: compute_depth_layer returns 0 and overwrites stale depth_layer bits.
			for (int i = 0; i < INSTANCE_COUNT; i++) {
				uint32_t layer = Helper::compute_depth_layer(cfg.pass_mode, scene_data, instances[i]);
				surfaces[i].sort.depth_layer = layer;
				CHECK_EQ(surfaces[i].sort.depth_layer, 0u);
				rl_shadow.add_element(&surfaces[i]);
			}

			rl_shadow.sort_by_key_range(0, rl_shadow.elements.size());
			LocalVector<uint32_t> repeats;
			uint32_t shadow_draw_calls = Helper::count_draw_calls(rl_shadow, 0, rl_shadow.elements.size(), &repeats);

			// Identical instances merge into exactly one instanced draw call per active LOD level.
			CHECK_EQ(shadow_draw_calls, uint32_t(LOD_COUNT));
			CHECK(shadow_draw_calls < fragmented_draw_calls);
			CHECK_EQ(repeats[0], uint32_t(INSTANCE_COUNT / 2));
			CHECK_EQ(repeats[INSTANCE_COUNT / 2], uint32_t(INSTANCE_COUNT / 2));
		}
	}
}

TEST_CASE("[RenderForwardClustered] Shadow auto-batching preserves mirror and non-repeatable guards") {
	RenderSceneDataRD scene_data;
	scene_data.cam_transform = Transform3D(Basis(), Vector3(0, 0, 0));
	scene_data.cam_projection.set_perspective(70.0f, 1.0f, 0.1f, 100.0f);
	scene_data.shadow_pass = true;

	GeometryInstance instances[4];
	SurfaceCache surfaces[4];
	RenderList rl;

	for (int i = 0; i < 4; i++) {
		instances[i].transform = Transform3D(Basis(), Vector3(0, 0, -10.0f - i * 20.0f));
		instances[i].mirror = (i == 2); // Mirrored instance must not merge with non-mirrored.
		instances[i].flags_cache = (i == 3) ? Helper::MULTIMESH_FLAG : 0u;
		Helper::init_identical_surface(surfaces[i], instances[i], 0, 7);
		surfaces[i].sort.depth_layer = Helper::compute_depth_layer(PassMode::PASS_MODE_SHADOW, scene_data, instances[i]);
		rl.add_element(&surfaces[i]);
	}

	rl.sort_by_key_range(0, rl.elements.size());
	uint32_t draw_calls = Helper::count_draw_calls(rl, 0, rl.elements.size());

	// Instances 0 and 1 merge (1 call), instance 2 is mirrored (+1), instance 3 is MultiMesh (+1) => 3 calls.
	CHECK_EQ(draw_calls, 3u);
}

} // namespace TestRenderForwardClustered

#endif // FORWARD_RD_ENABLED

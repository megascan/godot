/**************************************************************************/
/*  test_motion_vectors.cpp                                               */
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

TEST_FORCE_LINK(test_motion_vectors)

#include "servers/rendering/renderer_compositor.h"
#include "servers/rendering/rendering_server_globals.h"

#ifdef FORWARD_RD_ENABLED
#include "servers/rendering/renderer_rd/forward_clustered/render_forward_clustered.h"
#endif // FORWARD_RD_ENABLED

#ifdef MOBILE_RD_ENABLED
#include "servers/rendering/renderer_rd/forward_mobile/render_forward_mobile.h"
#endif // MOBILE_RD_ENABLED

namespace TestMotionVectors {

// Lightweight RendererCompositor stub modeling RendererCompositorRD's draw-phase pending frame tracking
// without requiring a live GPU device or duplicating rendering server sub-singletons.
class PendingFrameTestCompositor : public RendererCompositor {
	uint64_t frame = 1;
	double delta = 0.0;
	double time = 0.0;
	bool in_frame = false;

public:
	RendererCanvasRender *get_canvas() override { return nullptr; }
	RendererSceneRender *get_scene() override { return nullptr; }
	RendererFog *get_fog() override { return nullptr; }
	RendererGI *get_gi() override { return nullptr; }
	RendererLightStorage *get_light_storage() override { return nullptr; }
	RendererMaterialStorage *get_material_storage() override { return nullptr; }
	RendererMeshStorage *get_mesh_storage() override { return nullptr; }
	RendererParticlesStorage *get_particles_storage() override { return nullptr; }
	RendererTextureStorage *get_texture_storage() override { return nullptr; }
	RendererUtilities *get_utilities() override { return nullptr; }

	void set_boot_image_with_stretch(const Ref<Image> &p_image, const Color &p_color, RSE::SplashStretchMode p_stretch_mode, bool p_use_filter = true) override {}
	void initialize() override {}
	void begin_frame(double p_frame_step) override {
		frame++;
		in_frame = true;
		delta = p_frame_step;
		time += p_frame_step;
	}
	void blit_render_targets_to_screen(DisplayServerEnums::WindowID p_screen, const RenderingServerTypes::BlitToScreen *p_render_targets, int p_amount) override {}
	bool is_opengl() override { return false; }
	void gl_end_frame(bool p_swap_buffers) override {}
	void end_frame(bool p_present) override { in_frame = false; }
	void finalize() override {}

	uint64_t get_frame_number() const override { return frame; }
	uint64_t get_pending_frame_number() const override { return in_frame ? frame : frame + 1; }
	double get_frame_delta_time() const override { return delta; }
	double get_total_time() const override { return time; }
	bool can_create_resources_async() const override { return false; }
};

struct ScopedTestCompositor {
	RendererCompositor *saved_rasterizer = nullptr;
	PendingFrameTestCompositor *compositor = nullptr;

	ScopedTestCompositor() {
		ERR_PRINT_OFF;
		compositor = memnew(PendingFrameTestCompositor);
		ERR_PRINT_ON;
		saved_rasterizer = RSG::rasterizer;
		RSG::rasterizer = compositor;
	}

	~ScopedTestCompositor() {
		RSG::rasterizer = saved_rasterizer;
		memdelete(compositor);
	}
};

TEST_CASE("[MotionVectors] RendererCompositor default get_pending_frame_number matches get_frame_number") {
	REQUIRE(RSG::rasterizer != nullptr);
	const uint64_t initial_frame = RSG::rasterizer->get_frame_number();
	CHECK_EQ(RSG::rasterizer->get_pending_frame_number(), initial_frame);

	RSG::rasterizer->begin_frame(0.016);
	CHECK_EQ(RSG::rasterizer->get_frame_number(), initial_frame + 1);
	CHECK_EQ(RSG::rasterizer->get_pending_frame_number(), initial_frame + 1);

	RSG::rasterizer->end_frame(false);
	CHECK_EQ(RSG::rasterizer->get_frame_number(), initial_frame + 1);
	CHECK_EQ(RSG::rasterizer->get_pending_frame_number(), initial_frame + 1);
}

TEST_CASE("[MotionVectors] Draw-phase pending frame tracking preserves post-draw visibility notifier frame") {
	ScopedTestCompositor scope;

	// Before first draw: frame is 1, pending draw target is 2.
	CHECK_EQ(RSG::rasterizer->get_frame_number(), 1u);
	CHECK_EQ(RSG::rasterizer->get_pending_frame_number(), 2u);

	// During draw 2: both getters report 2.
	scope.compositor->begin_frame(0.016);
	CHECK_EQ(RSG::rasterizer->get_frame_number(), 2u);
	CHECK_EQ(RSG::rasterizer->get_pending_frame_number(), 2u);

	// Visibility notifier stamped during draw 2.
	const uint64_t visible_in_frame = RSG::rasterizer->get_frame_number();
	CHECK_EQ(visible_in_frame, 2u);

	// After end_frame(): get_frame_number() stays 2 for RendererSceneCull::update_visibility_notifiers(),
	// while get_pending_frame_number() advances to 3 for between-draw transform flushes.
	scope.compositor->end_frame(true);
	CHECK_EQ(RSG::rasterizer->get_frame_number(), 2u);
	CHECK_EQ(visible_in_frame, RSG::rasterizer->get_frame_number());
	CHECK_EQ(RSG::rasterizer->get_pending_frame_number(), 3u);
}

#ifdef FORWARD_RD_ENABLED
struct ForwardClusteredTestAccessor : public RendererSceneRenderImplementation::RenderForwardClustered {
	using Instance = GeometryInstanceForwardClustered;
};
using ForwardClusteredInstance = ForwardClusteredTestAccessor::Instance;

static void simulate_forward_clustered_fill_render_list(ForwardClusteredInstance &r_inst) {
	const uint64_t frame = RSG::rasterizer->get_frame_number();
	if (r_inst.transform_status != ForwardClusteredInstance::TransformStatus::NONE && frame > r_inst.prev_transform_change_frame && r_inst.prev_transform_change_frame) {
		r_inst.prev_transform = r_inst.transform;
		r_inst.transform_status = ForwardClusteredInstance::TransformStatus::NONE;
	}
}

TEST_CASE("[MotionVectors] Forward+ continuous motion and onset across between-draw flushes") {
	ScopedTestCompositor scope;

	RenderGeometryInstanceBase::Data data;
	ForwardClusteredInstance inst;
	inst.data = &data;

	const AABB unit_aabb(Vector3(-1, -1, -1), Vector3(2, 2, 2));
	const Transform3D t0(Basis(), Vector3(0, 0, 0));
	const Transform3D t1(Basis(), Vector3(1, 0, 0));
	const Transform3D t2(Basis(), Vector3(2, 0, 0));
	const Transform3D t3(Basis(), Vector3(3, 0, 0));

	// Draw 2: initial placement at t0, then settle to stationary on draw 3.
	scope.compositor->begin_frame(0.016);
	inst.set_transform(t0, unit_aabb, unit_aabb);
	simulate_forward_clustered_fill_render_list(inst);
	scope.compositor->end_frame(true);

	scope.compositor->begin_frame(0.016);
	simulate_forward_clustered_fill_render_list(inst);
	CHECK_EQ(inst.prev_transform, t0);
	CHECK_EQ(inst.transform, t0);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::NONE);
	scope.compositor->end_frame(true);

	// Motion onset with a between-draw flush before draw 4.
	inst.set_transform(t1, unit_aabb, unit_aabb);
	CHECK_EQ(inst.prev_transform_change_frame, 4u);
	CHECK_EQ(inst.prev_transform, t0);
	CHECK_EQ(inst.transform, t1);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::MOVED);

	// Draw 4 (multiple passes/viewports): motion vector t0 -> t1 must be preserved across every pass.
	scope.compositor->begin_frame(0.016);
	simulate_forward_clustered_fill_render_list(inst);
	CHECK_EQ(inst.prev_transform, t0);
	CHECK_EQ(inst.transform, t1);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::MOVED);
	simulate_forward_clustered_fill_render_list(inst);
	CHECK_EQ(inst.prev_transform, t0);
	CHECK_EQ(inst.transform, t1);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::MOVED);
	scope.compositor->end_frame(true);

	// Continuous motion with two consecutive between-draw flushes before draw 5.
	inst.set_transform(t2, unit_aabb, unit_aabb);
	inst.set_transform(t3, unit_aabb, unit_aabb);
	CHECK_EQ(inst.prev_transform_change_frame, 5u);
	CHECK_EQ(inst.prev_transform, t1);
	CHECK_EQ(inst.transform, t3);

	// Draw 5: preserves full delta t1 -> t3.
	scope.compositor->begin_frame(0.016);
	simulate_forward_clustered_fill_render_list(inst);
	CHECK_EQ(inst.prev_transform, t1);
	CHECK_EQ(inst.transform, t3);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::MOVED);
	scope.compositor->end_frame(true);

	// Draw 6 (stationary): resets prev_transform to transform and clears status to NONE.
	scope.compositor->begin_frame(0.016);
	simulate_forward_clustered_fill_render_list(inst);
	CHECK_EQ(inst.prev_transform, t3);
	CHECK_EQ(inst.transform, t3);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::NONE);
	scope.compositor->end_frame(true);
}

TEST_CASE("[MotionVectors] Forward+ reset_motion_vectors keeps zero velocity across between-draw flushes") {
	ScopedTestCompositor scope;

	RenderGeometryInstanceBase::Data data;
	ForwardClusteredInstance inst;
	inst.data = &data;

	const AABB unit_aabb(Vector3(-1, -1, -1), Vector3(2, 2, 2));
	const Transform3D t0(Basis(), Vector3(0, 0, 0));
	const Transform3D t_teleport(Basis(), Vector3(100, 0, 0));

	// Draw 2: initial position t0.
	scope.compositor->begin_frame(0.016);
	inst.set_transform(t0, unit_aabb, unit_aabb);
	simulate_forward_clustered_fill_render_list(inst);
	scope.compositor->end_frame(true);

	// Between draw 2 and draw 3: teleport flush followed by another between-draw set_transform().
	inst.set_transform(t_teleport, unit_aabb, unit_aabb);
	inst.reset_motion_vectors();
	CHECK_EQ(inst.prev_transform, t_teleport);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::TELEPORTED);

	inst.set_transform(t_teleport, unit_aabb, unit_aabb);
	CHECK_EQ(inst.prev_transform_change_frame, 3u);
	CHECK_EQ(inst.prev_transform, t_teleport);
	CHECK_EQ(inst.transform, t_teleport);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::TELEPORTED);

	// Draw 3: stays teleported with zero motion delta across multiple viewports.
	scope.compositor->begin_frame(0.016);
	simulate_forward_clustered_fill_render_list(inst);
	CHECK_EQ(inst.prev_transform, t_teleport);
	CHECK_EQ(inst.transform, t_teleport);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::TELEPORTED);
	scope.compositor->end_frame(true);

	// Draw 4 (stationary): transitions back to NONE.
	scope.compositor->begin_frame(0.016);
	simulate_forward_clustered_fill_render_list(inst);
	CHECK_EQ(inst.prev_transform, t_teleport);
	CHECK_EQ(inst.transform, t_teleport);
	CHECK_EQ(inst.transform_status, ForwardClusteredInstance::TransformStatus::NONE);
	scope.compositor->end_frame(true);
}
#endif // FORWARD_RD_ENABLED

#ifdef MOBILE_RD_ENABLED
struct ForwardMobileTestAccessor : public RendererSceneRenderImplementation::RenderForwardMobile {
	using Instance = GeometryInstanceForwardMobile;
};
using ForwardMobileInstance = ForwardMobileTestAccessor::Instance;

static void simulate_forward_mobile_fill_instance_data(ForwardMobileInstance &r_inst) {
	const uint64_t frame = RSG::rasterizer->get_frame_number();
	if (r_inst.prev_transform_dirty && frame > r_inst.prev_transform_change_frame && r_inst.prev_transform_change_frame) {
		r_inst.prev_transform = r_inst.transform;
		r_inst.prev_transform_dirty = false;
	}
}

TEST_CASE("[MotionVectors] Mobile continuous motion, onset, multi-flush, multi-viewport, and stationary reset") {
	ScopedTestCompositor scope;

	RenderGeometryInstanceBase::Data data;
	ForwardMobileInstance inst;
	inst.data = &data;

	const AABB unit_aabb(Vector3(-1, -1, -1), Vector3(2, 2, 2));
	const Transform3D t0(Basis(), Vector3(0, 0, 0));
	const Transform3D t1(Basis(), Vector3(1, 0, 0));
	const Transform3D t2(Basis(), Vector3(2, 0, 0));
	const Transform3D t3(Basis(), Vector3(3, 0, 0));

	// Draw 2: initial placement at t0, then settle to stationary on draw 3.
	scope.compositor->begin_frame(0.016);
	inst.set_transform(t0, unit_aabb, unit_aabb);
	simulate_forward_mobile_fill_instance_data(inst);
	scope.compositor->end_frame(true);

	scope.compositor->begin_frame(0.016);
	simulate_forward_mobile_fill_instance_data(inst);
	CHECK_EQ(inst.prev_transform, t0);
	CHECK_EQ(inst.transform, t0);
	CHECK_FALSE(inst.prev_transform_dirty);
	scope.compositor->end_frame(true);

	// Motion onset with between-draw flush before draw 4.
	inst.set_transform(t1, unit_aabb, unit_aabb);
	CHECK_EQ(inst.prev_transform_change_frame, 4u);
	CHECK_EQ(inst.prev_transform, t0);
	CHECK_EQ(inst.transform, t1);
	CHECK(inst.prev_transform_dirty);

	// Draw 4 (multiple passes/viewports): preserves t0 -> t1 across all viewports.
	scope.compositor->begin_frame(0.016);
	simulate_forward_mobile_fill_instance_data(inst);
	CHECK_EQ(inst.prev_transform, t0);
	CHECK_EQ(inst.transform, t1);
	CHECK(inst.prev_transform_dirty);
	simulate_forward_mobile_fill_instance_data(inst);
	CHECK_EQ(inst.prev_transform, t0);
	CHECK_EQ(inst.transform, t1);
	CHECK(inst.prev_transform_dirty);
	scope.compositor->end_frame(true);

	// Continuous motion with two consecutive between-draw flushes before draw 5.
	inst.set_transform(t2, unit_aabb, unit_aabb);
	inst.set_transform(t3, unit_aabb, unit_aabb);
	CHECK_EQ(inst.prev_transform_change_frame, 5u);
	CHECK_EQ(inst.prev_transform, t1);
	CHECK_EQ(inst.transform, t3);

	// Draw 5: preserves full delta t1 -> t3.
	scope.compositor->begin_frame(0.016);
	simulate_forward_mobile_fill_instance_data(inst);
	CHECK_EQ(inst.prev_transform, t1);
	CHECK_EQ(inst.transform, t3);
	CHECK(inst.prev_transform_dirty);
	scope.compositor->end_frame(true);

	// Draw 6 (stationary): resets prev_transform to transform and clears prev_transform_dirty.
	scope.compositor->begin_frame(0.016);
	simulate_forward_mobile_fill_instance_data(inst);
	CHECK_EQ(inst.prev_transform, t3);
	CHECK_EQ(inst.transform, t3);
	CHECK_FALSE(inst.prev_transform_dirty);
	scope.compositor->end_frame(true);
}
#endif // MOBILE_RD_ENABLED

} // namespace TestMotionVectors

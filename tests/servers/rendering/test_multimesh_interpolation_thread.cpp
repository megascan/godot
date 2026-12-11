/**************************************************************************/
/*  test_multimesh_interpolation_thread.cpp                               */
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

TEST_FORCE_LINK(test_multimesh_interpolation_thread)

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/math/math_funcs.h"
#include "core/object/callable_mp.h"
#include "core/os/mutex.h"
#include "core/os/thread.h"
#include "core/templates/rid_owner.h"
#include "servers/display/display_server.h"
#include "servers/rendering/dummy/rasterizer_dummy.h"
#include "servers/rendering/renderer_compositor.h"
#include "servers/rendering/rendering_server_default.h"
#include "servers/rendering/rendering_server_globals.h"
#include "servers/rendering/storage/mesh_storage.h"
#include "servers/rendering/storage/utilities.h"
#include "tests/display_server_mock.h"

namespace TestMultiMeshInterpolationThread {

struct SavedRSG {
	bool threaded = false;
	RendererUtilities *utilities = nullptr;
	RendererLightStorage *light_storage = nullptr;
	RendererMaterialStorage *material_storage = nullptr;
	RendererMeshStorage *mesh_storage = nullptr;
	RendererParticlesStorage *particles_storage = nullptr;
	RendererTextureStorage *texture_storage = nullptr;
	RendererGI *gi = nullptr;
	RendererFog *fog = nullptr;
	RendererCameraAttributes *camera_attributes = nullptr;
	RendererCanvasRender *canvas_render = nullptr;
	RendererCompositor *rasterizer = nullptr;
	RendererCanvasCull *canvas = nullptr;
	RendererViewport *viewport = nullptr;
	RenderingMethod *scene = nullptr;

	void save() {
		threaded = RSG::threaded;
		utilities = RSG::utilities;
		light_storage = RSG::light_storage;
		material_storage = RSG::material_storage;
		mesh_storage = RSG::mesh_storage;
		particles_storage = RSG::particles_storage;
		texture_storage = RSG::texture_storage;
		gi = RSG::gi;
		fog = RSG::fog;
		camera_attributes = RSG::camera_attributes;
		canvas_render = RSG::canvas_render;
		rasterizer = RSG::rasterizer;
		canvas = RSG::canvas;
		viewport = RSG::viewport;
		scene = RSG::scene;
	}

	void restore() const {
		RSG::threaded = threaded;
		RSG::utilities = utilities;
		RSG::light_storage = light_storage;
		RSG::material_storage = material_storage;
		RSG::mesh_storage = mesh_storage;
		RSG::particles_storage = particles_storage;
		RSG::texture_storage = texture_storage;
		RSG::gi = gi;
		RSG::fog = fog;
		RSG::camera_attributes = camera_attributes;
		RSG::canvas_render = canvas_render;
		RSG::rasterizer = rasterizer;
		RSG::canvas = canvas;
		RSG::viewport = viewport;
		RSG::scene = scene;
	}
};

struct BufferUploadRecord {
	Thread::ID caller_thread = Thread::UNASSIGNED_ID;
	Vector<float> buffer;
};

class TrackingMeshStorage : public RendererMeshStorage {
	struct TrackedMultiMesh {
		Vector<float> buffer;
		MultiMeshInterpolator interpolator;
		int instances = 0;
		int visible_instances = -1;
	};

	mutable RID_Owner<TrackedMultiMesh, true> multimesh_owner;
	mutable Mutex records_mutex;
	Vector<BufferUploadRecord> upload_records;

public:
	bool owns_multimesh(RID p_rid) const { return multimesh_owner.owns(p_rid); }

	Vector<BufferUploadRecord> get_upload_records() const {
		MutexLock lock(records_mutex);
		return upload_records;
	}

	/* MESH API */
	RID mesh_allocate() override { return RID(); }
	void mesh_initialize(RID p_rid) override {}
	void mesh_free(RID p_rid) override {}
	void mesh_set_blend_shape_count(RID p_mesh, int p_blend_shape_count) override {}
	void mesh_add_surface(RID p_mesh, const RenderingServerTypes::SurfaceData &p_surface) override {}
	int mesh_get_blend_shape_count(RID p_mesh) const override { return 0; }
	void mesh_set_blend_shape_mode(RID p_mesh, RSE::BlendShapeMode p_mode) override {}
	RSE::BlendShapeMode mesh_get_blend_shape_mode(RID p_mesh) const override { return RSE::BLEND_SHAPE_MODE_NORMALIZED; }
	void mesh_surface_update_vertex_region(RID p_mesh, int p_surface, int p_offset, const Vector<uint8_t> &p_data) override {}
	void mesh_surface_update_attribute_region(RID p_mesh, int p_surface, int p_offset, const Vector<uint8_t> &p_data) override {}
	void mesh_surface_update_skin_region(RID p_mesh, int p_surface, int p_offset, const Vector<uint8_t> &p_data) override {}
	void mesh_surface_update_index_region(RID p_mesh, int p_surface, int p_offset, const Vector<uint8_t> &p_data) override {}
	void mesh_surface_set_material(RID p_mesh, int p_surface, RID p_material) override {}
	RID mesh_surface_get_material(RID p_mesh, int p_surface) const override { return RID(); }
	RenderingServerTypes::SurfaceData mesh_get_surface(RID p_mesh, int p_surface) const override { return RenderingServerTypes::SurfaceData(); }
	RID mesh_surface_get_vertex_buffer_rd_rid(RID p_mesh, int p_surface) const override { return RID(); }
	RID mesh_surface_get_attribute_buffer_rd_rid(RID p_mesh, int p_surface) const override { return RID(); }
	RID mesh_surface_get_skin_buffer_rd_rid(RID p_mesh, int p_surface) const override { return RID(); }
	RID mesh_surface_get_index_buffer_rd_rid(RID p_mesh, int p_surface) const override { return RID(); }
	int mesh_get_surface_count(RID p_mesh) const override { return 0; }
	void mesh_set_custom_aabb(RID p_mesh, const AABB &p_aabb) override {}
	AABB mesh_get_custom_aabb(RID p_mesh) const override { return AABB(); }
	AABB mesh_get_aabb(RID p_mesh, RID p_skeleton = RID()) override { return AABB(); }
	void mesh_set_path(RID p_mesh, const String &p_path) override {}
	String mesh_get_path(RID p_mesh) const override { return String(); }
	void mesh_set_shadow_mesh(RID p_mesh, RID p_shadow_mesh) override {}
	void mesh_surface_remove(RID p_mesh, int p_surface) override {}
	void mesh_clear(RID p_mesh) override {}
	void mesh_debug_usage(List<RenderingServerTypes::MeshInfo> *r_info) override {}
	bool mesh_needs_instance(RID p_mesh, bool p_has_skeleton) override { return false; }

	/* MESH INSTANCE */
	RID mesh_instance_create(RID p_base) override { return RID(); }
	void mesh_instance_free(RID p_rid) override {}
	void mesh_instance_set_skeleton(RID p_mesh_instance, RID p_skeleton) override {}
	void mesh_instance_set_blend_shape_weight(RID p_mesh_instance, int p_shape, float p_weight) override {}
	void mesh_instance_check_for_update(RID p_mesh_instance) override {}
	void mesh_instance_set_canvas_item_transform(RID p_mesh_instance, const Transform2D &p_transform) override {}
	void update_mesh_instances() override {}

	/* MULTIMESH API */
	RID _multimesh_allocate() override {
		return multimesh_owner.allocate_rid();
	}

	void _multimesh_initialize(RID p_rid) override {
		multimesh_owner.initialize_rid(p_rid, TrackedMultiMesh());
	}

	void _multimesh_free(RID p_rid) override {
		TrackedMultiMesh *mm = multimesh_owner.get_or_null(p_rid);
		ERR_FAIL_NULL(mm);
		_interpolation_data.notify_free_multimesh(p_rid);
		multimesh_owner.free(p_rid);
	}

	void _multimesh_allocate_data(RID p_multimesh, int p_instances, RSE::MultimeshTransformFormat p_transform_format, bool p_use_colors = false, bool p_use_custom_data = false, bool p_use_indirect = false) override {
		TrackedMultiMesh *mm = multimesh_owner.get_or_null(p_multimesh);
		ERR_FAIL_NULL(mm);
		mm->instances = p_instances;
		int stride = (p_transform_format == RSE::MULTIMESH_TRANSFORM_2D ? 8 : 12) + (p_use_colors ? 4 : 0) + (p_use_custom_data ? 4 : 0);
		mm->buffer.resize_initialized(p_instances * stride);
	}

	int _multimesh_get_instance_count(RID p_multimesh) const override {
		TrackedMultiMesh *mm = multimesh_owner.get_or_null(p_multimesh);
		ERR_FAIL_NULL_V(mm, 0);
		return mm->instances;
	}

	void _multimesh_set_mesh(RID p_multimesh, RID p_mesh) override {}
	void _multimesh_instance_set_transform(RID p_multimesh, int p_index, const Transform3D &p_transform) override {}
	void _multimesh_instance_set_transform_2d(RID p_multimesh, int p_index, const Transform2D &p_transform) override {}
	void _multimesh_instance_set_color(RID p_multimesh, int p_index, const Color &p_color) override {}
	void _multimesh_instance_set_custom_data(RID p_multimesh, int p_index, const Color &p_color) override {}
	void _multimesh_set_custom_aabb(RID p_multimesh, const AABB &p_aabb) override {}
	AABB _multimesh_get_custom_aabb(RID p_multimesh) const override { return AABB(); }
	RID _multimesh_get_mesh(RID p_multimesh) const override { return RID(); }
	Transform3D _multimesh_instance_get_transform(RID p_multimesh, int p_index) const override { return Transform3D(); }
	Transform2D _multimesh_instance_get_transform_2d(RID p_multimesh, int p_index) const override { return Transform2D(); }
	Color _multimesh_instance_get_color(RID p_multimesh, int p_index) const override { return Color(); }
	Color _multimesh_instance_get_custom_data(RID p_multimesh, int p_index) const override { return Color(); }

	void _multimesh_set_buffer(RID p_multimesh, const Vector<float> &p_buffer) override {
		TrackedMultiMesh *mm = multimesh_owner.get_or_null(p_multimesh);
		ERR_FAIL_NULL(mm);
		mm->buffer = p_buffer;

		MutexLock lock(records_mutex);
		BufferUploadRecord rec;
		rec.caller_thread = Thread::get_caller_id();
		rec.buffer = p_buffer;
		upload_records.push_back(rec);
	}

	RID _multimesh_get_command_buffer_rd_rid(RID p_multimesh) const override { return RID(); }
	RID _multimesh_get_buffer_rd_rid(RID p_multimesh) const override { return RID(); }

	Vector<float> _multimesh_get_buffer(RID p_multimesh) const override {
		TrackedMultiMesh *mm = multimesh_owner.get_or_null(p_multimesh);
		ERR_FAIL_NULL_V(mm, Vector<float>());
		return mm->buffer;
	}

	void _multimesh_set_visible_instances(RID p_multimesh, int p_visible) override {
		TrackedMultiMesh *mm = multimesh_owner.get_or_null(p_multimesh);
		ERR_FAIL_NULL(mm);
		mm->visible_instances = p_visible;
	}

	int _multimesh_get_visible_instances(RID p_multimesh) const override {
		TrackedMultiMesh *mm = multimesh_owner.get_or_null(p_multimesh);
		ERR_FAIL_NULL_V(mm, 0);
		return mm->visible_instances;
	}

	AABB _multimesh_get_aabb(RID p_multimesh) override { return AABB(); }

	MultiMeshInterpolator *_multimesh_get_interpolator(RID p_multimesh) const override {
		TrackedMultiMesh *mm = multimesh_owner.get_or_null(p_multimesh);
		ERR_FAIL_NULL_V(mm, nullptr);
		return &mm->interpolator;
	}

	/* SKELETON API */
	RID skeleton_allocate() override { return RID(); }
	void skeleton_initialize(RID p_rid) override {}
	void skeleton_free(RID p_rid) override {}
	void skeleton_allocate_data(RID p_skeleton, int p_bones, bool p_2d_skeleton = false) override {}
	int skeleton_get_bone_count(RID p_skeleton) const override { return 0; }
	void skeleton_bone_set_transform(RID p_skeleton, int p_bone, const Transform3D &p_transform) override {}
	Transform3D skeleton_bone_get_transform(RID p_skeleton, int p_bone) const override { return Transform3D(); }
	void skeleton_bone_set_transform_2d(RID p_skeleton, int p_bone, const Transform2D &p_transform) override {}
	Transform2D skeleton_bone_get_transform_2d(RID p_skeleton, int p_bone) const override { return Transform2D(); }
	void skeleton_set_base_transform_2d(RID p_skeleton, const Transform2D &p_base_transform) override {}
	void skeleton_update_dependency(RID p_base, DependencyTracker *p_instance) override {}
};

class TrackingUtilities : public RendererUtilities {
	TrackingMeshStorage *mesh_storage = nullptr;

public:
	explicit TrackingUtilities(TrackingMeshStorage *p_mesh_storage) :
			mesh_storage(p_mesh_storage) {}

	RSE::InstanceType get_base_type(RID p_rid) const override {
		if (mesh_storage && mesh_storage->owns_multimesh(p_rid)) {
			return RSE::INSTANCE_MULTIMESH;
		}
		return RSE::INSTANCE_NONE;
	}

	bool free(RID p_rid) override {
		if (mesh_storage && mesh_storage->owns_multimesh(p_rid)) {
			mesh_storage->multimesh_free(p_rid);
			return true;
		}
		return false;
	}

	void base_update_dependency(RID p_base, DependencyTracker *p_instance) override {}
	RID visibility_notifier_allocate() override { return RID(); }
	void visibility_notifier_initialize(RID p_notifier) override {}
	void visibility_notifier_free(RID p_notifier) override {}
	void visibility_notifier_set_aabb(RID p_notifier, const AABB &p_aabb) override {}
	void visibility_notifier_set_callbacks(RID p_notifier, const Callable &p_enter_callable, const Callable &p_exit_callable) override {}
	AABB visibility_notifier_get_aabb(RID p_notifier) const override { return AABB(); }
	void visibility_notifier_call(RID p_notifier, bool p_enter, bool p_deferred) override {}
	void capture_timestamps_begin() override {}
	void capture_timestamp(const String &p_name) override {}
	uint32_t get_captured_timestamps_count() const override { return 0; }
	uint64_t get_captured_timestamps_frame() const override { return 0; }
	uint64_t get_captured_timestamp_gpu_time(uint32_t p_index) const override { return 0; }
	uint64_t get_captured_timestamp_cpu_time(uint32_t p_index) const override { return 0; }
	String get_captured_timestamp_name(uint32_t p_index) const override { return String(); }
	void update_dirty_resources() override {}
	void set_debug_generate_wireframes(bool p_generate) override {}
	bool has_os_feature(const String &p_feature) const override { return false; }
	void update_memory_info() override {}
	uint64_t get_rendering_info(RSE::RenderingInfo p_info) override { return 0; }
	String get_video_adapter_name() const override { return String(); }
	String get_video_adapter_vendor() const override { return String(); }
	RenderingDeviceEnums::DeviceType get_video_adapter_type() const override { return RenderingDeviceEnums::DEVICE_TYPE_OTHER; }
	String get_video_adapter_api_version() const override { return String(); }
	Size2i get_maximum_viewport_size() const override { return Size2i(1, 1); }
	uint32_t get_maximum_shader_varyings() const override { return 0; }
	uint64_t get_maximum_uniform_buffer_size() const override { return 0; }
};

class TrackingCompositor : public RendererCompositor {
	const SavedRSG *saved_rsg = nullptr;
	TrackingMeshStorage *mesh_storage = nullptr;
	TrackingUtilities *utilities = nullptr;

public:
	static inline const SavedRSG *active_saved_rsg = nullptr;
	static inline TrackingCompositor *last_created = nullptr;

	explicit TrackingCompositor(const SavedRSG *p_saved_rsg) :
			saved_rsg(p_saved_rsg) {
		mesh_storage = memnew(TrackingMeshStorage);
		utilities = memnew(TrackingUtilities(mesh_storage));
		last_created = this;
	}

	~TrackingCompositor() override {
		if (last_created == this) {
			last_created = nullptr;
		}
		memdelete(utilities);
		memdelete(mesh_storage);
	}

	static RendererCompositor *_create_current() {
		return memnew(TrackingCompositor(active_saved_rsg));
	}

	static void make_current() {
		_create_func = _create_current;
		low_end = false;
	}

	TrackingMeshStorage *get_tracking_mesh_storage() const { return mesh_storage; }

	RendererCanvasRender *get_canvas() override { return saved_rsg->canvas_render; }
	RendererSceneRender *get_scene() override { return saved_rsg->rasterizer->get_scene(); }
	RendererFog *get_fog() override { return saved_rsg->fog; }
	RendererGI *get_gi() override { return saved_rsg->gi; }
	RendererLightStorage *get_light_storage() override { return saved_rsg->light_storage; }
	RendererMaterialStorage *get_material_storage() override { return saved_rsg->material_storage; }
	RendererMeshStorage *get_mesh_storage() override { return mesh_storage; }
	RendererParticlesStorage *get_particles_storage() override { return saved_rsg->particles_storage; }
	RendererTextureStorage *get_texture_storage() override { return saved_rsg->texture_storage; }
	RendererUtilities *get_utilities() override { return utilities; }

	void set_boot_image_with_stretch(const Ref<Image> &p_image, const Color &p_color, RSE::SplashStretchMode p_stretch_mode, bool p_use_filter = true) override {}
	void initialize() override {}
	void begin_frame(double p_frame_step) override {}
	void blit_render_targets_to_screen(DisplayServerEnums::WindowID p_screen, const RenderingServerTypes::BlitToScreen *p_render_targets, int p_amount) override {}
	bool is_opengl() override { return false; }
	void gl_end_frame(bool p_swap_buffers) override {}
	void end_frame(bool p_present) override {}
	void finalize() override {}

	uint64_t get_frame_number() const override { return 1; }
	double get_frame_delta_time() const override { return 0.0; }
	double get_total_time() const override { return 0.0; }
	bool can_create_resources_async() const override { return false; }
};

struct CaptureThreadHelper {
	static inline Thread::ID captured = Thread::UNASSIGNED_ID;
	static void capture() {
		captured = Thread::get_caller_id();
	}
};

struct ScopedRenderingServerFixture {
	SavedRSG saved_rsg;
	Input *owned_input = nullptr;
	DisplayServer *owned_display_server = nullptr;
	RenderingServerDefault *server = nullptr;
	TrackingMeshStorage *mesh_storage = nullptr;
	Thread::ID render_thread_id = Thread::UNASSIGNED_ID;

	explicit ScopedRenderingServerFixture(bool p_create_thread) {
		saved_rsg.save();
		TrackingCompositor::active_saved_rsg = &saved_rsg;
		TrackingCompositor::last_created = nullptr;
		TrackingCompositor::make_current();

		if (p_create_thread && DisplayServer::get_singleton() == nullptr) {
			if (Input::get_singleton() == nullptr) {
				owned_input = memnew(Input);
			}
			owned_display_server = memnew(DisplayServerMock);
		}

		server = memnew(RenderingServerDefault(p_create_thread));
		ERR_PRINT_OFF;
		server->init();
		ERR_PRINT_ON;

		REQUIRE(TrackingCompositor::last_created != nullptr);
		mesh_storage = TrackingCompositor::last_created->get_tracking_mesh_storage();
		REQUIRE(mesh_storage != nullptr);

		// Capture the render thread ID directly from a command queued onto the server.
		CaptureThreadHelper::captured = Thread::UNASSIGNED_ID;
		server->call_on_render_thread(callable_mp_static(&CaptureThreadHelper::capture));
		server->sync();
		render_thread_id = CaptureThreadHelper::captured;
	}

	~ScopedRenderingServerFixture() {
		if (server) {
			server->finish();
			memdelete(server);
			server = nullptr;
		}
		if (owned_display_server) {
			memdelete(owned_display_server);
			owned_display_server = nullptr;
		}
		if (owned_input) {
			memdelete(owned_input);
			owned_input = nullptr;
		}
		TrackingCompositor::active_saved_rsg = nullptr;
		RasterizerDummy::make_current();
		saved_rsg.restore();
	}
};

static Vector<float> make_single_instance_3d_buffer(const Vector3 &p_origin) {
	Vector<float> buf;
	buf.resize(12);
	float *w = buf.ptrw();
	w[0] = 1.0f;
	w[1] = 0.0f;
	w[2] = 0.0f;
	w[3] = p_origin.x;
	w[4] = 0.0f;
	w[5] = 1.0f;
	w[6] = 0.0f;
	w[7] = p_origin.y;
	w[8] = 0.0f;
	w[9] = 0.0f;
	w[10] = 1.0f;
	w[11] = p_origin.z;
	return buf;
}

static void check_buffer_approx_equal(const Vector<float> &p_actual, const Vector<float> &p_expected) {
	REQUIRE_EQ(p_actual.size(), p_expected.size());
	for (int i = 0; i < p_actual.size(); i++) {
		CHECK(Math::is_equal_approx(p_actual[i], p_expected[i]));
	}
}

static void run_multimesh_interpolation_thread_test(bool p_create_thread) {
	ScopedRenderingServerFixture fixture(p_create_thread);

	if (p_create_thread) {
		CHECK_NE(fixture.render_thread_id, Thread::MAIN_ID);
		CHECK_FALSE(fixture.server->is_on_render_thread());
	} else {
		CHECK_EQ(fixture.render_thread_id, Thread::MAIN_ID);
		CHECK(fixture.server->is_on_render_thread());
	}

	fixture.server->set_physics_interpolation_enabled(true);

	RID mm = fixture.server->multimesh_create();
	REQUIRE(mm.is_valid());
	fixture.server->multimesh_allocate_data(mm, 1, RSE::MULTIMESH_TRANSFORM_3D, false, false, false);
	fixture.server->multimesh_set_physics_interpolated(mm, true);

	const Vector<float> buf_prev = make_single_instance_3d_buffer(Vector3(1.0f, 2.0f, 3.0f));
	const Vector<float> buf_curr = make_single_instance_3d_buffer(Vector3(11.0f, 22.0f, 33.0f));
	fixture.server->multimesh_set_buffer_interpolated(mm, buf_curr, buf_prev);

	// Frame interpolation upload via pre_draw(true).
	fixture.server->pre_draw(true);
	fixture.server->sync();

	// First tick moves the multimesh from curr to prev list; second tick retires it and uploads buf_curr.
	fixture.server->tick();
	fixture.server->tick();
	fixture.server->sync();

	const Vector<BufferUploadRecord> records = fixture.mesh_storage->get_upload_records();
	REQUIRE_EQ(records.size(), 2);

	for (int i = 0; i < records.size(); i++) {
		CHECK_EQ(records[i].caller_thread, fixture.render_thread_id);
	}

	const float f = float(Engine::get_singleton()->get_physics_interpolation_fraction());
	Vector<float> expected_interpolated;
	expected_interpolated.resize(buf_curr.size());
	for (int i = 0; i < buf_curr.size(); i++) {
		expected_interpolated.write[i] = Math::lerp(buf_prev[i], buf_curr[i], f);
	}

	check_buffer_approx_equal(records[0].buffer, expected_interpolated);
	check_buffer_approx_equal(records[1].buffer, buf_curr);

	fixture.server->free_rid(mm);
	fixture.server->sync();
}

TEST_CASE("[MultiMesh][Interpolation] Separate render thread executes pre_draw and tick buffer uploads on render thread") {
	run_multimesh_interpolation_thread_test(true);
}

TEST_CASE("[MultiMesh][Interpolation] Single-threaded RenderingServer executes pre_draw and tick buffer uploads on main thread") {
	run_multimesh_interpolation_thread_test(false);
}

} // namespace TestMultiMeshInterpolationThread

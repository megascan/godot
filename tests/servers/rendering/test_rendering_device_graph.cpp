/**************************************************************************/
/*  test_rendering_device_graph.cpp                                       */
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

#pragma once

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_rendering_device_graph)

#include "servers/rendering/rendering_device_graph.h"

namespace TestRenderingDeviceGraph {

struct RecordedPipelineBarrier {
	BitField<RDD::PipelineStageBits> src_stages = {};
	BitField<RDD::PipelineStageBits> dst_stages = {};
	LocalVector<RDD::TextureBarrier> texture_barriers;
};

class StubRenderingDeviceDriver : public RenderingDeviceDriver {
	MultiviewCapabilities multiview_capabilities;
	FragmentShadingRateCapabilities fsr_capabilities;
	FragmentDensityMapCapabilities fdm_capabilities;
	Capabilities capabilities;

public:
	LocalVector<RecordedPipelineBarrier> recorded_barriers;

	Error initialize(uint32_t p_device_index, uint32_t p_frame_count) override { return OK; }

	BufferID buffer_create(uint64_t p_size, BitField<BufferUsageBits> p_usage, MemoryAllocationType p_allocation_type, uint64_t p_frames_drawn) override { return BufferID(); }
	bool buffer_set_texel_format(BufferID p_buffer, DataFormat p_format) override { return false; }
	void buffer_free(BufferID p_buffer) override {}
	uint64_t buffer_get_allocation_size(BufferID p_buffer) override { return 0; }
	uint8_t *buffer_map(BufferID p_buffer) override { return nullptr; }
	void buffer_unmap(BufferID p_buffer) override {}
	uint8_t *buffer_persistent_map_advance(BufferID p_buffer, uint64_t p_frames_drawn) override { return nullptr; }
	uint64_t buffer_get_dynamic_offsets(Span<BufferID> p_buffers) override { return 0; }
	uint64_t buffer_get_device_address(BufferID p_buffer) override { return 0; }

	TextureID texture_create(const TextureFormat &p_format, const TextureView &p_view) override { return TextureID(); }
	TextureSamples texture_get_nearest_supported_samples(const TextureFormat &p_format) override { return TEXTURE_SAMPLES_1; }
	TextureID texture_create_from_extension(uint64_t p_native_texture, TextureType p_type, DataFormat p_format, uint32_t p_array_layers, bool p_depth_stencil, uint32_t p_mipmaps) override { return TextureID(); }
	TextureID texture_create_shared(TextureID p_original_texture, const TextureView &p_view) override { return TextureID(); }
	TextureID texture_create_shared_from_slice(TextureID p_original_texture, const TextureView &p_view, TextureSliceType p_slice_type, uint32_t p_layer, uint32_t p_layers, uint32_t p_mipmap, uint32_t p_mipmaps) override { return TextureID(); }
	void texture_free(TextureID p_texture) override {}
	uint64_t texture_get_allocation_size(TextureID p_texture) override { return 0; }
	void texture_get_copyable_layout(TextureID p_texture, const TextureSubresource &p_subresource, TextureCopyableLayout *r_layout) override {}
	Vector<uint8_t> texture_get_data(TextureID p_texture, uint32_t p_layer) override { return Vector<uint8_t>(); }
	BitField<TextureUsageBits> texture_get_usages_supported_by_format(DataFormat p_format, bool p_cpu_readable) override { return {}; }
	bool texture_can_make_shared_with_format(TextureID p_texture, DataFormat p_format, bool &r_raw_reinterpretation) override { return false; }

	SamplerID sampler_create(const SamplerState &p_state) override { return SamplerID(); }
	void sampler_free(SamplerID p_sampler) override {}
	bool sampler_is_format_supported_for_filter(DataFormat p_format, SamplerFilter p_filter) override { return false; }

	VertexFormatID vertex_format_create(Span<VertexAttribute> p_vertex_attribs, const VertexAttributeBindingsMap &p_vertex_bindings) override { return VertexFormatID(); }
	void vertex_format_free(VertexFormatID p_vertex_format) override {}

	void command_pipeline_barrier(
			CommandBufferID p_cmd_buffer,
			BitField<PipelineStageBits> p_src_stages,
			BitField<PipelineStageBits> p_dst_stages,
			VectorView<MemoryAccessBarrier> p_memory_barriers,
			VectorView<BufferBarrier> p_buffer_barriers,
			VectorView<TextureBarrier> p_texture_barriers,
			VectorView<AccelerationStructureBarrier> p_acceleration_structure_barriers) override {
		RecordedPipelineBarrier barrier;
		barrier.src_stages = p_src_stages;
		barrier.dst_stages = p_dst_stages;
		for (uint32_t i = 0; i < p_texture_barriers.size(); i++) {
			barrier.texture_barriers.push_back(p_texture_barriers[i]);
		}
		recorded_barriers.push_back(barrier);
	}

	FenceID fence_create() override { return FenceID(); }
	Error fence_wait(FenceID p_fence) override { return OK; }
	void fence_free(FenceID p_fence) override {}

	SemaphoreID semaphore_create() override { return SemaphoreID(); }
	void semaphore_free(SemaphoreID p_semaphore) override {}

	CommandQueueFamilyID command_queue_family_get(BitField<CommandQueueFamilyBits> p_cmd_queue_family_bits, RenderingContextDriver::SurfaceID p_surface) override { return CommandQueueFamilyID(); }
	CommandQueueID command_queue_create(CommandQueueFamilyID p_cmd_queue_family, bool p_identify_as_main_queue) override { return CommandQueueID(); }
	Error command_queue_execute_and_present(CommandQueueID p_cmd_queue, VectorView<SemaphoreID> p_wait_semaphores, VectorView<CommandBufferID> p_cmd_buffers, VectorView<SemaphoreID> p_cmd_semaphores, FenceID p_cmd_fence, VectorView<SwapChainID> p_swap_chains) override { return OK; }
	void command_queue_free(CommandQueueID p_cmd_queue) override {}

	CommandPoolID command_pool_create(CommandQueueFamilyID p_cmd_queue_family, CommandBufferType p_cmd_buffer_type) override { return CommandPoolID(); }
	bool command_pool_reset(CommandPoolID p_cmd_pool) override { return true; }
	void command_pool_free(CommandPoolID p_cmd_pool) override {}

	CommandBufferID command_buffer_create(CommandPoolID p_cmd_pool) override { return CommandBufferID(); }
	bool command_buffer_begin(CommandBufferID p_cmd_buffer) override { return true; }
	bool command_buffer_begin_secondary(CommandBufferID p_cmd_buffer, RenderPassID p_render_pass, uint32_t p_subpass, FramebufferID p_framebuffer) override { return true; }
	void command_buffer_end(CommandBufferID p_cmd_buffer) override {}
	void command_buffer_execute_secondary(CommandBufferID p_cmd_buffer, VectorView<CommandBufferID> p_secondary_cmd_buffers) override {}

	SwapChainID swap_chain_create(RenderingContextDriver::SurfaceID p_surface) override { return SwapChainID(); }
	Error swap_chain_resize(CommandQueueID p_cmd_queue, SwapChainID p_swap_chain, uint32_t p_desired_framebuffer_count) override { return OK; }
	FramebufferID swap_chain_acquire_framebuffer(CommandQueueID p_cmd_queue, SwapChainID p_swap_chain, bool &r_resize_required) override { return FramebufferID(); }
	RenderPassID swap_chain_get_render_pass(SwapChainID p_swap_chain) override { return RenderPassID(); }
	DataFormat swap_chain_get_format(SwapChainID p_swap_chain) override { return DATA_FORMAT_MAX; }
	ColorSpace swap_chain_get_color_space(SwapChainID p_swap_chain) override { return COLOR_SPACE_MAX; }
	bool swap_chain_get_hdr_output_supported(SwapChainID p_swap_chain) override { return false; }
	void swap_chain_free(SwapChainID p_swap_chain) override {}

	FramebufferID framebuffer_create(RenderPassID p_render_pass, VectorView<TextureID> p_attachments, uint32_t p_width, uint32_t p_height) override { return FramebufferID(); }
	void framebuffer_free(FramebufferID p_framebuffer) override {}

	ShaderID shader_create_from_container(const Ref<RenderingShaderContainer> &p_shader_container, const Vector<ImmutableSampler> &p_immutable_samplers) override { return ShaderID(); }
	void shader_free(ShaderID p_shader) override {}
	void shader_destroy_modules(ShaderID p_shader) override {}

	UniformSetID uniform_set_create(VectorView<BoundUniform> p_uniforms, ShaderID p_shader, uint32_t p_set_index, int p_linear_pool_index) override { return UniformSetID(); }
	void uniform_set_free(UniformSetID p_uniform_set) override {}
	uint32_t uniform_sets_get_dynamic_offsets(VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count) const override { return 0; }
	void command_uniform_set_prepare_for_use(CommandBufferID p_cmd_buffer, UniformSetID p_uniform_set, ShaderID p_shader, uint32_t p_set_index) override {}

	void command_clear_buffer(CommandBufferID p_cmd_buffer, BufferID p_buffer, uint64_t p_offset, uint64_t p_size) override {}
	void command_copy_buffer(CommandBufferID p_cmd_buffer, BufferID p_src_buffer, BufferID p_dst_buffer, VectorView<BufferCopyRegion> p_regions) override {}
	void command_copy_texture(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, VectorView<TextureCopyRegion> p_regions) override {}
	void command_resolve_texture(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, uint32_t p_src_layer, uint32_t p_src_mipmap, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, uint32_t p_dst_layer, uint32_t p_dst_mipmap) override {}
	void command_clear_color_texture(CommandBufferID p_cmd_buffer, TextureID p_texture, TextureLayout p_texture_layout, const Color &p_color, const TextureSubresourceRange &p_subresources) override {}
	void command_clear_depth_stencil_texture(CommandBufferID p_cmd_buffer, TextureID p_texture, TextureLayout p_texture_layout, float p_depth, uint8_t p_stencil, const TextureSubresourceRange &p_subresources) override {}
	void command_copy_buffer_to_texture(CommandBufferID p_cmd_buffer, BufferID p_src_buffer, TextureID p_dst_texture, TextureLayout p_dst_texture_layout, VectorView<BufferTextureCopyRegion> p_regions) override {}
	void command_copy_texture_to_buffer(CommandBufferID p_cmd_buffer, TextureID p_src_texture, TextureLayout p_src_texture_layout, BufferID p_dst_buffer, VectorView<BufferTextureCopyRegion> p_regions) override {}

	void pipeline_free(PipelineID p_pipeline) override {}
	void command_bind_push_constants(CommandBufferID p_cmd_buffer, ShaderID p_shader, uint32_t p_first_index, VectorView<uint32_t> p_data) override {}
	bool pipeline_cache_create(const Vector<uint8_t> &p_data) override { return false; }
	void pipeline_cache_free() override {}
	size_t pipeline_cache_query_size() override { return 0; }
	Vector<uint8_t> pipeline_cache_serialize() override { return Vector<uint8_t>(); }

	RenderPassID render_pass_create(VectorView<Attachment> p_attachments, VectorView<Subpass> p_subpasses, VectorView<SubpassDependency> p_subpass_dependencies, uint32_t p_view_count, AttachmentReference p_fragment_density_map_attachment) override { return RenderPassID(); }
	void render_pass_free(RenderPassID p_render_pass) override {}

	void command_begin_render_pass(CommandBufferID p_cmd_buffer, RenderPassID p_render_pass, FramebufferID p_framebuffer, CommandBufferType p_cmd_buffer_type, const Rect2i &p_rect, VectorView<RenderPassClearValue> p_clear_values) override {}
	void command_end_render_pass(CommandBufferID p_cmd_buffer) override {}
	void command_next_render_subpass(CommandBufferID p_cmd_buffer, CommandBufferType p_cmd_buffer_type) override {}
	void command_render_set_viewport(CommandBufferID p_cmd_buffer, VectorView<Rect2i> p_viewports) override {}
	void command_render_set_scissor(CommandBufferID p_cmd_buffer, VectorView<Rect2i> p_scissors) override {}
	void command_render_clear_attachments(CommandBufferID p_cmd_buffer, VectorView<AttachmentClear> p_attachment_clears, VectorView<Rect2i> p_rects) override {}

	void command_bind_render_pipeline(CommandBufferID p_cmd_buffer, PipelineID p_pipeline) override {}
	void command_bind_render_uniform_sets(CommandBufferID p_cmd_buffer, VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count, uint32_t p_dynamic_offsets) override {}

	void command_render_draw(CommandBufferID p_cmd_buffer, uint32_t p_vertex_count, uint32_t p_instance_count, uint32_t p_base_vertex, uint32_t p_first_instance) override {}
	void command_render_draw_indexed(CommandBufferID p_cmd_buffer, uint32_t p_index_count, uint32_t p_instance_count, uint32_t p_first_index, int32_t p_vertex_offset, uint32_t p_first_instance) override {}
	void command_render_draw_indexed_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, uint32_t p_draw_count, uint32_t p_stride) override {}
	void command_render_draw_indexed_indirect_count(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, BufferID p_count_buffer, uint64_t p_count_buffer_offset, uint32_t p_max_draw_count, uint32_t p_stride) override {}
	void command_render_draw_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, uint32_t p_draw_count, uint32_t p_stride) override {}
	void command_render_draw_indirect_count(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset, BufferID p_count_buffer, uint64_t p_count_buffer_offset, uint32_t p_max_draw_count, uint32_t p_stride) override {}

	void command_render_bind_vertex_buffers(CommandBufferID p_cmd_buffer, uint32_t p_binding_count, const BufferID *p_buffers, const uint64_t *p_offsets, uint64_t p_dynamic_offsets) override {}
	void command_render_bind_index_buffer(CommandBufferID p_cmd_buffer, BufferID p_buffer, IndexBufferFormat p_format, uint64_t p_offset) override {}

	void command_render_set_blend_constants(CommandBufferID p_cmd_buffer, const Color &p_constants) override {}
	void command_render_set_line_width(CommandBufferID p_cmd_buffer, float p_width) override {}

	PipelineID render_pipeline_create(
			ShaderID p_shader,
			VertexFormatID p_vertex_format,
			RenderPrimitive p_render_primitive,
			PipelineRasterizationState p_rasterization_state,
			PipelineMultisampleState p_multisample_state,
			PipelineDepthStencilState p_depth_stencil_state,
			PipelineColorBlendState p_blend_state,
			VectorView<int32_t> p_color_attachments,
			BitField<PipelineDynamicStateFlags> p_dynamic_state,
			RenderPassID p_render_pass,
			uint32_t p_render_subpass,
			VectorView<PipelineSpecializationConstant> p_specialization_constants) override { return PipelineID(); }

	void command_bind_compute_pipeline(CommandBufferID p_cmd_buffer, PipelineID p_pipeline) override {}
	void command_bind_compute_uniform_sets(CommandBufferID p_cmd_buffer, VectorView<UniformSetID> p_uniform_sets, ShaderID p_shader, uint32_t p_first_set_index, uint32_t p_set_count, uint32_t p_dynamic_offsets) override {}
	void command_compute_dispatch(CommandBufferID p_cmd_buffer, uint32_t p_x_groups, uint32_t p_y_groups, uint32_t p_z_groups) override {}
	void command_compute_dispatch_indirect(CommandBufferID p_cmd_buffer, BufferID p_indirect_buffer, uint64_t p_offset) override {}
	PipelineID compute_pipeline_create(ShaderID p_shader, VectorView<PipelineSpecializationConstant> p_specialization_constants) override { return PipelineID(); }

	AccelerationStructureID blas_create(VectorView<AccelerationStructureGeometry> p_geometries, BitField<AccelerationStructureFlagBits> p_flags) override { return AccelerationStructureID(); }
	AccelerationStructureID tlas_create(uint32_t p_max_instance_count, BitField<AccelerationStructureFlagBits> p_flags) override { return AccelerationStructureID(); }
	void acceleration_structure_instance_write(uint8_t *r_driver_instance, const AccelerationStructureInstance &p_instance) override {}
	void acceleration_structure_free(AccelerationStructureID p_acceleration_structure) override {}
	uint32_t acceleration_structure_get_scratch_size_bytes(AccelerationStructureID p_acceleration_structure) override { return 0; }

	RaytracingPipelineID raytracing_pipeline_create(VectorView<PipelineShader> p_shaders, VectorView<uint32_t> p_raygen_shader_indices, VectorView<uint32_t> p_miss_shader_indices, VectorView<HitGroup> p_hit_groups, uint32_t p_max_trace_recursion_depth, ShaderID p_layout_defining_shader) override { return RaytracingPipelineID(); }
	void raytracing_pipeline_free(RaytracingPipelineID p_pipeline) override {}
	bool raytracing_pipeline_get_shader_group_handles(RaytracingPipelineID p_pipeline, uint32_t p_group_index_offset, VectorView<uint32_t> p_group_indices, uint8_t *r_data, uint32_t p_data_stride_bytes) override { return false; }

	void command_build_blas(CommandBufferID p_cmd_buffer, AccelerationStructureID p_acceleration_structure, BufferID p_scratch_buffer) override {}
	void command_build_tlas(CommandBufferID p_cmd_buffer, AccelerationStructureID p_acceleration_structure, BufferID p_scratch_buffer, BufferID p_instance_buffer, uint32_t p_instance_offset, uint32_t p_instance_count) override {}
	void command_bind_raytracing_pipeline(CommandBufferID p_cmd_buffer, RaytracingPipelineID p_pipeline) override {}
	void command_bind_raytracing_uniform_set(CommandBufferID p_cmd_buffer, UniformSetID p_uniform_set, ShaderID p_shader, uint32_t p_set_index) override {}
	void command_trace_rays(CommandBufferID p_cmd_buffer, const ShaderBindingTable &p_raygen_sbt, const ShaderBindingTable &p_miss_sbt, const ShaderBindingTable &p_hit_sbt, uint32_t p_width, uint32_t p_height, uint32_t p_depth) override {}

	QueryPoolID timestamp_query_pool_create(uint32_t p_query_count) override { return QueryPoolID(); }
	void timestamp_query_pool_free(QueryPoolID p_pool_id) override {}
	void timestamp_query_pool_get_results(QueryPoolID p_pool_id, uint32_t p_query_count, uint64_t *r_results) override {}
	uint64_t timestamp_query_result_to_time(uint64_t p_result) override { return 0; }
	void command_timestamp_query_pool_reset(CommandBufferID p_cmd_buffer, QueryPoolID p_pool_id, uint32_t p_query_count) override {}
	void command_timestamp_write(CommandBufferID p_cmd_buffer, QueryPoolID p_pool_id, uint32_t p_index) override {}

	void command_begin_label(CommandBufferID p_cmd_buffer, const char *p_label_name, const Color &p_color) override {}
	void command_end_label(CommandBufferID p_cmd_buffer) override {}
	void command_insert_breadcrumb(CommandBufferID p_cmd_buffer, uint32_t p_data) override {}

	void begin_segment(uint32_t p_frame_index, uint32_t p_frames_drawn) override {}
	void end_segment() override {}

	void set_object_name(ObjectType p_type, ID p_driver_id, const String &p_name) override {}
	uint64_t get_resource_native_handle(DriverResource p_type, ID p_driver_id) override { return 0; }
	uint64_t get_total_memory_used() override { return 0; }
	uint64_t get_lazily_memory_used() override { return 0; }
	uint64_t limit_get(Limit p_limit) override { return 0; }
	bool has_feature(Features p_feature) override { return false; }
	const MultiviewCapabilities &get_multiview_capabilities() override { return multiview_capabilities; }
	const FragmentShadingRateCapabilities &get_fragment_shading_rate_capabilities() override { return fsr_capabilities; }
	const FragmentDensityMapCapabilities &get_fragment_density_map_capabilities() override { return fdm_capabilities; }
	String get_api_name() const override { return "Stub"; }
	String get_api_version() const override { return "1.0"; }
	String get_pipeline_cache_uuid() const override { return ""; }
	const Capabilities &get_capabilities() const override { return capabilities; }
	const RenderingShaderContainerFormat &get_shader_container_format() const override {
		static const RenderingShaderContainerFormat *null_format = nullptr;
		return *null_format;
	}
};

static RDD::RenderPassID stub_render_pass_create(RenderingDeviceDriver *p_driver, VectorView<RDD::AttachmentLoadOp> p_load_ops, VectorView<RDD::AttachmentStoreOp> p_store_ops, void *p_user_data) {
	return RDD::RenderPassID(1);
}

static RDG::ResourceTracker *create_depth_texture_tracker(uint64_t p_texture_id) {
	RDG::ResourceTracker *tracker = RDG::resource_tracker_create();
	tracker->texture_driver_id = RDD::TextureID(p_texture_id);
	tracker->texture_size = Size2i(64, 64);
	tracker->texture_subresources.aspect.set_flag(RDD::TEXTURE_ASPECT_DEPTH_BIT);
	tracker->texture_subresources.base_mipmap = 0;
	tracker->texture_subresources.mipmap_count = 1;
	tracker->texture_subresources.base_layer = 0;
	tracker->texture_subresources.layer_count = 1;
	return tracker;
}

static bool find_texture_transition(
		const LocalVector<RecordedPipelineBarrier> &p_barriers,
		RDD::TextureID p_texture,
		RDD::TextureLayout p_prev_layout,
		RDD::TextureLayout p_next_layout,
		RecordedPipelineBarrier &r_barrier,
		RDD::TextureBarrier &r_texture_barrier) {
	for (const RecordedPipelineBarrier &barrier : p_barriers) {
		for (const RDD::TextureBarrier &tb : barrier.texture_barriers) {
			if (tb.texture == p_texture && tb.prev_layout == p_prev_layout && tb.next_layout == p_next_layout) {
				r_barrier = barrier;
				r_texture_barrier = tb;
				return true;
			}
		}
	}
	return false;
}

TEST_CASE("[RenderingDeviceGraph] Outgoing barrier from depth resolve attachment to texture sample") {
	StubRenderingDeviceDriver driver;
	RDG graph;
	graph.initialize(&driver, &stub_render_pass_create, 1, RDD::CommandQueueFamilyID(1), 0);

	RDG::ResourceTracker *depth_resolve_tracker = create_depth_texture_tracker(101);
	RDD::CommandBufferID cmd_buffer(1);
	RDG::CommandBufferPool cmd_pool;

	BitField<RDD::PipelineStageBits> depth_resolve_stages = {};
	depth_resolve_stages.set_flag(RDD::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT);
	depth_resolve_stages.set_flag(RDD::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT);
	depth_resolve_stages.set_flag(RDD::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

	graph.begin();
	graph.add_draw_list_begin(RDD::RenderPassID(1), RDD::FramebufferID(1), Rect2i(0, 0, 64, 64), VectorView<RDG::AttachmentOperation>(), VectorView<RDD::RenderPassClearValue>(), depth_resolve_stages);
	graph.add_draw_list_usage(depth_resolve_tracker, RDG::RESOURCE_USAGE_ATTACHMENT_DEPTH_RESOLVE_READ_WRITE);
	graph.add_draw_list_end();

	graph.add_compute_list_begin();
	graph.add_compute_list_bind_pipeline(RDD::PipelineID(1));
	graph.add_compute_list_usage(depth_resolve_tracker, RDG::RESOURCE_USAGE_TEXTURE_SAMPLE);
	graph.add_compute_list_end();
	graph.end(true, false, cmd_buffer, cmd_pool);

	RecordedPipelineBarrier barrier;
	RDD::TextureBarrier tex_barrier;
	REQUIRE(find_texture_transition(
			driver.recorded_barriers,
			depth_resolve_tracker->texture_driver_id,
			RDD::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
			RDD::TEXTURE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			barrier,
			tex_barrier));

	CHECK(barrier.src_stages.has_flag(RDD::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT));
	CHECK(barrier.src_stages.has_flag(RDD::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT));
	CHECK(barrier.src_stages.has_flag(RDD::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT));
	CHECK(barrier.dst_stages.has_flag(RDD::PIPELINE_STAGE_COMPUTE_SHADER_BIT));

	CHECK(tex_barrier.src_access.has_flag(RDD::BARRIER_ACCESS_COLOR_ATTACHMENT_WRITE_BIT));
	CHECK(tex_barrier.src_access.has_flag(RDD::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT));
	CHECK(tex_barrier.src_access.has_flag(RDD::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT));
	CHECK(tex_barrier.dst_access.has_flag(RDD::BARRIER_ACCESS_SHADER_READ_BIT));

	RDG::resource_tracker_free(depth_resolve_tracker);
	graph.finalize();
}

TEST_CASE("[RenderingDeviceGraph] Incoming barrier into depth resolve attachment") {
	StubRenderingDeviceDriver driver;
	RDG graph;
	graph.initialize(&driver, &stub_render_pass_create, 1, RDD::CommandQueueFamilyID(1), 0);

	RDG::ResourceTracker *depth_resolve_tracker = create_depth_texture_tracker(102);
	RDD::CommandBufferID cmd_buffer(1);
	RDG::CommandBufferPool cmd_pool;

	BitField<RDD::PipelineStageBits> depth_resolve_stages = {};
	depth_resolve_stages.set_flag(RDD::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT);
	depth_resolve_stages.set_flag(RDD::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT);
	depth_resolve_stages.set_flag(RDD::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

	graph.begin();
	graph.add_compute_list_begin();
	graph.add_compute_list_bind_pipeline(RDD::PipelineID(1));
	graph.add_compute_list_usage(depth_resolve_tracker, RDG::RESOURCE_USAGE_TEXTURE_SAMPLE);
	graph.add_compute_list_end();

	graph.add_draw_list_begin(RDD::RenderPassID(1), RDD::FramebufferID(1), Rect2i(0, 0, 64, 64), VectorView<RDG::AttachmentOperation>(), VectorView<RDD::RenderPassClearValue>(), depth_resolve_stages);
	graph.add_draw_list_usage(depth_resolve_tracker, RDG::RESOURCE_USAGE_ATTACHMENT_DEPTH_RESOLVE_READ_WRITE);
	graph.add_draw_list_end();
	graph.end(true, false, cmd_buffer, cmd_pool);

	RecordedPipelineBarrier barrier;
	RDD::TextureBarrier tex_barrier;
	REQUIRE(find_texture_transition(
			driver.recorded_barriers,
			depth_resolve_tracker->texture_driver_id,
			RDD::TEXTURE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			RDD::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
			barrier,
			tex_barrier));

	CHECK(barrier.src_stages.has_flag(RDD::PIPELINE_STAGE_COMPUTE_SHADER_BIT));
	CHECK(barrier.dst_stages.has_flag(RDD::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT));
	CHECK(barrier.dst_stages.has_flag(RDD::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT));
	CHECK(barrier.dst_stages.has_flag(RDD::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT));

	CHECK(tex_barrier.src_access.has_flag(RDD::BARRIER_ACCESS_SHADER_READ_BIT));
	CHECK(tex_barrier.dst_access.has_flag(RDD::BARRIER_ACCESS_COLOR_ATTACHMENT_WRITE_BIT));
	CHECK(tex_barrier.dst_access.has_flag(RDD::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT));
	CHECK(tex_barrier.dst_access.has_flag(RDD::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT));

	RDG::resource_tracker_free(depth_resolve_tracker);
	graph.finalize();
}

TEST_CASE("[RenderingDeviceGraph] Regular depth-stencil attachment omits color output stages and write access") {
	StubRenderingDeviceDriver driver;
	RDG graph;
	graph.initialize(&driver, &stub_render_pass_create, 1, RDD::CommandQueueFamilyID(1), 0);

	RDG::ResourceTracker *depth_tracker = create_depth_texture_tracker(103);
	RDD::CommandBufferID cmd_buffer(1);
	RDG::CommandBufferPool cmd_pool;

	BitField<RDD::PipelineStageBits> depth_stages = {};
	depth_stages.set_flag(RDD::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT);
	depth_stages.set_flag(RDD::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT);

	graph.begin();
	graph.add_draw_list_begin(RDD::RenderPassID(1), RDD::FramebufferID(1), Rect2i(0, 0, 64, 64), VectorView<RDG::AttachmentOperation>(), VectorView<RDD::RenderPassClearValue>(), depth_stages);
	graph.add_draw_list_usage(depth_tracker, RDG::RESOURCE_USAGE_ATTACHMENT_DEPTH_STENCIL_READ_WRITE);
	graph.add_draw_list_end();

	graph.add_compute_list_begin();
	graph.add_compute_list_bind_pipeline(RDD::PipelineID(1));
	graph.add_compute_list_usage(depth_tracker, RDG::RESOURCE_USAGE_TEXTURE_SAMPLE);
	graph.add_compute_list_end();

	graph.add_draw_list_begin(RDD::RenderPassID(1), RDD::FramebufferID(1), Rect2i(0, 0, 64, 64), VectorView<RDG::AttachmentOperation>(), VectorView<RDD::RenderPassClearValue>(), depth_stages);
	graph.add_draw_list_usage(depth_tracker, RDG::RESOURCE_USAGE_ATTACHMENT_DEPTH_STENCIL_READ_WRITE);
	graph.add_draw_list_end();
	graph.end(true, false, cmd_buffer, cmd_pool);

	RecordedPipelineBarrier outgoing_barrier;
	RDD::TextureBarrier outgoing_tex_barrier;
	REQUIRE(find_texture_transition(
			driver.recorded_barriers,
			depth_tracker->texture_driver_id,
			RDD::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
			RDD::TEXTURE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			outgoing_barrier,
			outgoing_tex_barrier));

	CHECK_FALSE(outgoing_barrier.src_stages.has_flag(RDD::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT));
	CHECK(outgoing_barrier.src_stages.has_flag(RDD::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT));
	CHECK(outgoing_barrier.src_stages.has_flag(RDD::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT));
	CHECK_FALSE(outgoing_tex_barrier.src_access.has_flag(RDD::BARRIER_ACCESS_COLOR_ATTACHMENT_WRITE_BIT));
	CHECK(outgoing_tex_barrier.src_access.has_flag(RDD::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT));
	CHECK(outgoing_tex_barrier.src_access.has_flag(RDD::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT));

	RecordedPipelineBarrier incoming_barrier;
	RDD::TextureBarrier incoming_tex_barrier;
	REQUIRE(find_texture_transition(
			driver.recorded_barriers,
			depth_tracker->texture_driver_id,
			RDD::TEXTURE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			RDD::TEXTURE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
			incoming_barrier,
			incoming_tex_barrier));

	CHECK_FALSE(incoming_barrier.dst_stages.has_flag(RDD::PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT));
	CHECK(incoming_barrier.dst_stages.has_flag(RDD::PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT));
	CHECK(incoming_barrier.dst_stages.has_flag(RDD::PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT));
	CHECK_FALSE(incoming_tex_barrier.dst_access.has_flag(RDD::BARRIER_ACCESS_COLOR_ATTACHMENT_WRITE_BIT));
	CHECK(incoming_tex_barrier.dst_access.has_flag(RDD::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT));
	CHECK(incoming_tex_barrier.dst_access.has_flag(RDD::BARRIER_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT));

	RDG::resource_tracker_free(depth_tracker);
	graph.finalize();
}

} // namespace TestRenderingDeviceGraph

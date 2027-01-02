#pragma once

#include "rex_engine/gfx/core/viewport.h"
#include "rex_engine/gfx/core/scissor_rect.h"
#include "rex_engine/gfx/core/resource_state.h"
#include "rex_engine/gfx/core/primitive_topology.h"
#include "rex_engine/gfx/core/texture_format.h"

#include "rex_engine/gfx/resources/buffer.h"
#include "rex_engine/gfx/resources/render_target.h"
#include "rex_engine/gfx/resources/clear_state.h"
#include "rex_engine/gfx/resources/vertex_buffer.h"
#include "rex_engine/gfx/resources/index_buffer.h"
#include "rex_engine/gfx/resources/root_signature.h"
#include "rex_engine/gfx/resources/pipeline_state.h"
#include "rex_engine/gfx/resources/constant_buffer.h"
#include "rex_engine/gfx/resources/clear_state.h"
#include "rex_engine/gfx/resources/structured_buffer.h"
#include "rex_engine/gfx/resources/gpu_buffer.h"

#include "rex_engine/gfx/system/command_allocator.h"
#include "rex_engine/gfx/system/view_heap.h"
#include "rex_engine/gfx/system/resource_view_type.h"

#include "rex_engine/gfx/system/graphics_context.h"

#include "rex_std/span.h"

namespace rex
{
	namespace gfx
	{
		class GraphicsEngine;
		class UploadDataAllocation;
	}

	namespace gfx
	{
		class PipelineState;
		class UploadBuffer;
		class Buffer;
		class ConstantBuffer;
		class VertexBuffer;
		class IndexBuffer;
		class UploadBuffer;
		class Texture2D;
		class Material;
		class DepthStencilBuffer;
		class UnorderedAccessBuffer;
		class RenderEngine;

		struct InputAssembler
		{
			VertexBuffer* vb;
			IndexBuffer* ib;
			PrimitiveTopology topology;
			s32 vb_slot;
		};

		class RenderContext : public GraphicsContext
		{
		public:
			RenderContext(gfx::GraphicsEngine* owningEngine);

			// ---------------------------
			// RENDER COMMANDS
			// ---------------------------

			// Calls the graphics API set_render_target function with a null depth stencil buffer
			void set_render_target(RenderTargetBase* colorRenderTarget);
			// Calls the graphics API clear_render_target function with a null depth stencil buffer
			void clear_render_target(RenderTargetBase* renderTarget);
			// Set the vertex buffer of the context, always assigned to input slot 0
			void set_vertex_buffer(VertexBuffer* vb);
			// Set the input assembler
			void set_input_assembler(const InputAssembler& ia);
			// Set the pipeline state and root signature of the context
			void set_pipeline_state(PipelineState* pso, RootSignature* rootSig);
			// Use the swapchain backbuffer as render target, matching the viewport and scissor rect to it
			void use_swapchain_framebuffer();

			// Implemented by Graphics API specific derived classes
			// ----------------------------------------------------------------
			// Set the viewport of the context
			virtual void set_viewport(const Viewport& vp) = 0;
			// Set the scissor rect of the context
			virtual void set_scissor_rect(const ScissorRect& rect) = 0;

			// Transition a constant buffer's resource state
			virtual void transition_buffer(ConstantBuffer* resource, ResourceState state) = 0;
			// Transition a vertex buffer's resource state
			virtual void transition_buffer(VertexBuffer* resource, ResourceState state) = 0;
			// Transition an index buffer's resource state
			virtual void transition_buffer(IndexBuffer* resource, ResourceState state) = 0;
			// Transition a upload buffer's resource state
			virtual void transition_buffer(UploadBuffer* resource, ResourceState state) = 0;
			// Transition a texture's resource state
			virtual void transition_buffer(Texture2D* resource, ResourceState state) = 0;
			// Transition a render target's resource state
			virtual void transition_buffer(RenderTargetBase* resource, ResourceState state) = 0;
			// Transition an unordered access buffer's resource state
			virtual void transition_buffer(UnorderedAccessBuffer* resource, ResourceState state) = 0;
			// Transition a depth stencil buffer's resource state
			virtual void transition_buffer(DepthStencilBuffer* resource, ResourceState state) = 0;
			// Transition a structured buffer's resource state
			virtual void transition_buffer(StructuredBuffer* resource, ResourceState state) = 0;
			// Transition a gpu buffer's resource state
			virtual void transition_buffer(GpuBuffer* resource, ResourceState state) = 0;
			// Set the render target of the context
			virtual void set_render_target(RenderTargetBase* colorRenderTarget, DepthStencilBuffer* depthRenderTarget) = 0;
			// Clear the render target of the context
			virtual void clear_render_target(RenderTargetBase* renderTarget, DepthStencilBuffer* depthRenderTarget) = 0;
			// Clears the depth stencil target of the context
			virtual void clear_depth_stencil_target(DepthStencilBuffer* depthRenderTarget) = 0;
			// Set the vertex buffer of the context
			virtual void set_vertex_buffer(VertexBuffer* vb, s32 startSlot) = 0;
			// Set the index buffer of the context
			virtual void set_index_buffer(IndexBuffer* ib) = 0;
			// Set the primitive topology of the context
			virtual void set_primitive_topology(PrimitiveTopology topology) = 0;
			// Set the blend factor of the context
			virtual void set_blend_factor(const f32 blendFactor[4]) = 0;
			// Set the blend factor of the context
			virtual void set_blend_factor(const BlendFactor& blendFactor) = 0;
			// Set the root signature of the context
			virtual void set_root_signature(RootSignature* rootSignature) = 0;
			// Set the pipeline state of the context
			virtual void set_pipeline_state(PipelineState* pso) = 0;
			// Set the graphics root descriptor table of the context
			virtual void bind_view_table(s32 paramIdx, const ResourceView* startView) = 0;
			// Bind a constant buffer to the pipeline, tied to a param slot
			virtual void bind_constant_buffer(s32 paramIdx, u64 gpuAddress) = 0;
			virtual void bind_constant_buffer(s32 paramIdx, ConstantBuffer* constantBuffer) = 0;
			// Binds a texture to the pipeline, tied to a param slot
			virtual void bind_texture2d(s32 paramIdx, const ResourceView* textureView) = 0;
			virtual void bind_texture2d(s32 paramIdx, Texture2D* texture) = 0;
			// Bind a shader resource to the pipeline, tied to a param slot
			virtual void bind_shader_resource(s32 paramIdx, u64 gpuAddress) = 0;
			// Bind an unordered access to the pipeline, tied to a param slot
			virtual void bind_unordered_access_buffer(s32 paramIdx, u64 gpuAddress) = 0;

			// Draw an indexed primitive
			virtual void draw_indexed(s32 indexCount, s32 startIndexLocation, s32 baseVertexLocation, s32 startInstanceLocation) = 0;
			// Draw instances of indexed primitive
			virtual void draw_indexed_instanced(s32 indexCountPerInstance, s32 instanceCount, s32 startIndexLocation, s32 baseVertexLocation, s32 startInstanceLocation) = 0;

			// ---------------------------
			// COPY COMMANDS
			// ---------------------------
			// Copy views into a heap that's accessible to shaders
			const ResourceView* copy_views(ResourceViewType resourceType, const rsl::vector<const ResourceView*>& views);

			// Implemented by Graphics API specific derived classes
			// ----------------------------------------------------------------
			// Update a constant buffer's data
			virtual void update_buffer(ConstantBuffer* buffer, const void* data, rsl::memory_size size) = 0;
			virtual void update_buffer(ConstantBuffer* buffer, const void* data, rsl::memory_size size, s32 offset) = 0;
			// Update a vertex buffer's data
			virtual void update_buffer(VertexBuffer* buffer, const void* data, rsl::memory_size size) = 0;
			virtual void update_buffer(VertexBuffer* buffer, const void* data, rsl::memory_size size, s32 offset) = 0;
			// Update an index buffer's data
			virtual void update_buffer(IndexBuffer* buffer, const void* data, rsl::memory_size size) = 0;
			virtual void update_buffer(IndexBuffer* buffer, const void* data, rsl::memory_size size, s32 offset) = 0;
			// Update an unordered access buffer's data
			virtual void update_buffer(UnorderedAccessBuffer* buffer, const void* data, rsl::memory_size size) = 0;
			virtual void update_buffer(UnorderedAccessBuffer* buffer, const void* data, rsl::memory_size size, s32 offset) = 0;
			// Update an structured buffer's data
			virtual void update_buffer(StructuredBuffer* buffer, const void* data, rsl::memory_size size) = 0;
			virtual void update_buffer(StructuredBuffer* buffer, const void* data, rsl::memory_size size, s32 offset) = 0;
			// Update part of a gpu buffer's data
			virtual void update_buffer(GpuBuffer* buffer, const void* data, rsl::memory_size size, s32 offset) = 0;

			// Allocate a section of the upload buffer to the user to copy directly into
			virtual UploadDataAllocation allocate_upload_region(rsl::memory_size size) = 0;
			virtual void upload_allocated_region(UnorderedAccessBuffer* buffer, UploadDataAllocation uploadAllocation, s32 offset = 0) = 0;

			// Update a texture's data
			virtual void update_texture2d(Texture2D* texture, const void* data) = 0;
			virtual void copy_rt_to_texture2d(RenderTargetBase* rt, Texture2D* texture) = 0;

			// Set stencil buffer data
			virtual void set_stencil_value(u8 value) = 0;

		protected:
			void type_specific_reset(const ContextResetData& resetData);

		private:
			// Copy views into a heap that's accessible to shaders
			const ResourceView* copy_views(ViewHeap* dstHeap, const rsl::vector<const ResourceView*>& views);

			RenderEngine* owning_render_engine();

		private:
			ViewHeap* m_shader_visible_srv_heap;      // the srv view heap that's accessible to shaders
			ViewHeap* m_shader_visible_sampler_heap;  // the sampler view heap that's accessible to shaders
		};
	}
}
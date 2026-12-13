#pragma once

#include "rex_engine/gfx/rendering/render_pass.h"

#include "rex_engine/gfx/resources/constant_buffer.h"

#include "rex_std/memory.h"

namespace rex
{
	namespace gfx
	{
		struct CompositePassCreationInfo
		{
			RenderTargetBase* src_render_target;
			RenderTargetBase* dst_render_target;
		};

		// Copies the source render target onto the destination render target.
		// The source is upscaled with point sampling, keeping its aspect ratio.
		// When the destination is big enough, the source is scaled by a whole number, so every source pixel covers the same amount of destination pixels.
		// The area of the destination not covered by the source is filled with black.
		class CompositePass : public RenderPass
		{
		public:
			CompositePass(const CompositePassCreationInfo& creationInfo);

			void render(rex::gfx::RenderContext* renderCtx);

		private:
			RenderPassDesc create_desc(const CompositePassCreationInfo& creationInfo) const;

			void init(const CompositePassCreationInfo& creationInfo);

			void init_vb(RenderContext* renderCtx);
			void init_ib(RenderContext* renderCtx);
			void init_shader_params(const CompositePassCreationInfo& creationInfo);

			// Calculate where on the destination the source gets drawn and upload it to the gpu
			void update_dst_rect(RenderContext* renderCtx, s32 dstWidth, s32 dstHeight);

		private:

			// The vertex buffer for a single tile
			// As we use instanced rendering, we only store 4 vertices
			rsl::unique_ptr<rex::gfx::VertexBuffer> m_tiles_vb_gpu;
			// The index buffer for a single tile
			// It's just 6 indices, allowing us to make a single quad
			rsl::unique_ptr<rex::gfx::IndexBuffer> m_tiles_ib_gpu;

			// Holds the rect on the destination the source is drawn to
			rsl::unique_ptr<rex::gfx::ConstantBuffer> m_metadata_cb;

			ResourceView* m_src_shader_resource_view;
			RenderTargetBase* m_src_render_target_texture;
			RenderTargetBase* m_dst_render_target_texture;

			// The destination size the rect was last calculated for, so it only gets recalculated when the destination resizes
			s32 m_cached_dst_width;
			s32 m_cached_dst_height;
		};
	}
}
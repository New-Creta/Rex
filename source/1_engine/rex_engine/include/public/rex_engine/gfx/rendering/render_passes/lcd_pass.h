#pragma once

#include "rex_engine/gfx/rendering/render_pass.h"
#include "rex_engine/gfx/rendering/lcd_frame.h"

#include "rex_engine/gfx/resources/vertex_buffer.h"
#include "rex_engine/gfx/resources/index_buffer.h"
#include "rex_engine/gfx/resources/constant_buffer.h"
#include "rex_engine/gfx/resources/unordered_access_buffer.h"

#include "rex_std/memory.h"

namespace rex
{
	namespace gfx
	{
		struct LcdPassCreationInfo
		{
			// The render target where the pass will render to
			RenderTargetBase* render_target;
		};

		// Draws a full Game Boy frame (background, window and sprites) from an LcdFrame.
		// The frame gets uploaded to the GPU as is and the pixel shader decodes it, the same way the LCD would.
		class LcdPass : public RenderPass
		{
		public:
			LcdPass(const LcdPassCreationInfo& creationInfo);

			void render(RenderContext* renderCtx, const LcdFrame& frame);

		private:
			RenderPassDesc create_desc(const LcdPassCreationInfo& creationInfo) const;

			void init_vb(RenderContext* renderCtx);
			void init_ib(RenderContext* renderCtx);
			void init_shader_params(RenderContext* renderCtx);

		private:
			// A single quad covering the entire render target
			rsl::unique_ptr<VertexBuffer> m_quad_vb_gpu;
			rsl::unique_ptr<IndexBuffer> m_quad_ib_gpu;

			rsl::unique_ptr<ConstantBuffer> m_metadata_cb;
			// The LcdFrame, copied to the GPU every frame
			rsl::unique_ptr<UnorderedAccessBuffer> m_lcd_gpu;

			RenderTargetBase* m_render_target;
		};
	}
}
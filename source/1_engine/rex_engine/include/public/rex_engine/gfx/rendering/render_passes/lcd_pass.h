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
		// The frame lives on the GPU as is and the pixel shader decodes it, the same way the LCD would.
		class LcdPass : public RenderPass
		{
		public:
			LcdPass(const LcdPassCreationInfo& creationInfo);

			// Upload the parts of the frame that changed, clear the changes and draw the frame
			void render(RenderContext* renderCtx, const LcdFrame& frame, LcdFrameChanges& changes);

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
			// The GPU's copy of the LcdFrame, only the parts that changed get uploaded
			rsl::unique_ptr<UnorderedAccessBuffer> m_lcd_gpu;
			// The frame the GPU's copy was uploaded from, a different frame needs to be uploaded in full
			const LcdFrame* m_uploaded_frame;

			RenderTargetBase* m_render_target;
		};
	}
}
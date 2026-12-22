#pragma once

#include "rex_engine/gfx/rendering/render_pass.h"
#include "rex_engine/gfx/rendering/lcd_frame.h"
#include "rex_engine/gfx/rendering/quad.h"

#include "rex_engine/gfx/resources/constant_buffer.h"
#include "rex_engine/gfx/resources/unordered_access_buffer.h"

#include "rex_std/array.h"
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
		// Video memory, OAM and the Super Game Boy's attribute map live on the GPU and keep their contents between frames,
		// only what changed gets uploaded again. The pixel shader decodes them the same way the LCD would.
		// The registers are set right before every draw. A frame is drawn with 1 draw per range of scanlines,
		// each draw limited to its scanlines with a scissor rect.
		class LcdPass : public RenderPass
		{
		public:
			LcdPass(const LcdPassCreationInfo& creationInfo);

			// Upload what changed in the frame, clear the changes and draw the frame
			void render(RenderContext* renderCtx, LcdFrame& frame);

		private:
			RenderPassDesc create_desc(const LcdPassCreationInfo& creationInfo) const;

			void init_gpu_memory(RenderContext* renderCtx);

			// Upload the tiles, tile ids, OAM entries and attribute map that changed
			void upload_memory(RenderContext* renderCtx, const LcdFrame& frame);
			// Upload the registers of every range of scanlines whose registers differ from what's on the GPU
			void upload_registers(RenderContext* renderCtx, const LcdFrame& frame);
			// Upload the data that's the same for the whole frame, if it changed
			void upload_metadata(RenderContext* renderCtx, const LcdFrame& frame);

			// Draw a range of scanlines using the registers in a slot of the registers buffer
			void draw_line_range(RenderContext* renderCtx, s32 registersSlot, s32 firstLine, s32 endLine);

		private:
			// A single quad covering the entire render target
			rsl::unique_ptr<Quad> m_quad;

			// The GPU's copy of video memory, OAM and the attribute map
			rsl::unique_ptr<UnorderedAccessBuffer> m_vram_gpu;
			rsl::unique_ptr<UnorderedAccessBuffer> m_oam_gpu;
			rsl::unique_ptr<UnorderedAccessBuffer> m_sgb_attributes_gpu;

			// Render target size and whether the frame is coloured by a Super Game Boy
			rsl::unique_ptr<ConstantBuffer> m_metadata_cb;
			bool m_uploaded_sgb_enabled;

			// 1 slot of registers per range of scanlines, the slot of a range is bound right before it's drawn
			rsl::unique_ptr<ConstantBuffer> m_registers_cb;
			// The registers held by each slot on the GPU, so registers that didn't change don't get uploaded again
			rsl::array<LcdRegisters, lcd::g_screen_height_px> m_uploaded_registers;
			rsl::array<bool, lcd::g_screen_height_px> m_is_registers_slot_uploaded;

			// The frame the GPU's copy was uploaded from, a different frame needs to be uploaded in full
			const LcdFrame* m_uploaded_frame;

			RenderTargetBase* m_render_target;
		};
	}
}

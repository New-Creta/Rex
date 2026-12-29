#pragma once

#include "rex_engine/gfx/rendering/render_pass.h"
#include "rex_engine/gfx/rendering/lcd_frame.h"

#include "rex_engine/gfx/resources/gpu_buffer.h"
#include "rex_engine/gfx/resources/static_mesh.h"
#include "rex_engine/gfx/system/resource_view.h"

#include "rex_engine/memory/memory_types.h"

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

		// A range of scanlines drawn with the same registers.
		// It starts at first_line and runs until the first line of the next range, or the bottom of the screen
		struct LcdLineRange
		{
			s32 first_line;
			LcdRegisters registers;
		};

		// Draws a full Game Boy frame (background, window and sprites) from an LcdFrame.
		// The pixel shader decodes video memory, OAM and the Super Game Boy's attribute map the same way the LCD would.
		// The registers are set right before every draw. A frame uses as many draw calls as there are register changes.
		// Meaning if no register changes happen, a frame is drawn with a single draw. However if a scx change is done throughout
		// the frame, the draw will be split, always limited with scissor rects.
		//
		// Everything is uploaded every frame, even if nothing changed. This is on purpose:
		// - The amount of data is fixed by the Game Boy's hardware, it doesn't grow with the game. A bigger map or more characters
		//   still have to fit in the same 8KB of video memory and 40 sprites. It's 8712 bytes of memory (see LcdMemory),
		//   plus 16 bytes of metadata and 32 bytes of registers for every range of scanlines.
		// - That's about 0.5MB per second at 60 fps, while the PCIe bus to the GPU can move several thousands of MB per second.
		// - Uploading only what changed isn't free either. Every write has to compare and mark what it changed,
		//   and every changed part needs a copy command of its own instead of 1 copy for everything.
		// - Nobody has to track changes, so the game can write to the frame however it likes and the GPU can't end up with outdated data.
		//
		// This only holds because the data is small and has a fixed size. Don't copy this approach for data that grows with the game,
		// like the meshes, textures and transforms of a 3D scene.
		// If profiling ever shows this is a problem, keep a copy of the last uploaded LcdMemory in this pass
		// and skip the upload if it's equal. That doesn't affect the code writing to the frame.
		//
		// Everything the pass keeps on the GPU lives in a single buffer, as every buffer takes up at least 64KB of GPU memory
		// and all of it together fits in one. The constant buffers are bound by their address inside it,
		// the tile data, tile ids, OAM and the attribute map through a byte address view each.
		class LcdPass : public RenderPass
		{
		public:
			LcdPass(const LcdPassCreationInfo& creationInfo);

			// Upload the frame and draw it.
			// Nothing is drawn while the LCD is off, so the render target has to be cleared before calling this
			void render(RenderContext* renderCtx, const LcdFrame& frame);

		private:
			RenderPassDesc create_desc(const LcdPassCreationInfo& creationInfo) const;

			void init_gpu_memory();

			// Upload video memory, OAM and the attribute map
			void upload_memory(RenderContext* renderCtx, const LcdFrame& frame);
			// Upload the registers of every range of scanlines
			void upload_registers(RenderContext* renderCtx, const temp_vector<LcdLineRange>& lineRanges);
			// Upload the data that's the same for the whole frame
			void upload_metadata(RenderContext* renderCtx, const LcdFrame& frame);

			// Draw a range of scanlines using the registers in a slot of the registers buffer
			void draw_line_range(RenderContext* renderCtx, s32 registersSlot, s32 firstLine, s32 endLine);

		private:
			// A single quad covering the entire render target
			rsl::unique_ptr<StaticMesh> m_screen_quad;

			// All of the pass's data on the GPU: the registers, the metadata, video memory, OAM and the attribute map. See the layout in lcd_pass.cpp
			rsl::unique_ptr<GpuBuffer> m_gpu_memory;
			// Views that let the shader read video memory (tile data and tile ids), OAM and the attribute map out of the GPU memory
			rsl::unique_ptr<ResourceView> m_tile_data_view;
			rsl::unique_ptr<ResourceView> m_tile_ids_view;
			rsl::unique_ptr<ResourceView> m_oam_view;
			rsl::unique_ptr<ResourceView> m_sgb_attributes_view;

			RenderTargetBase* m_render_target;
		};
	}
}

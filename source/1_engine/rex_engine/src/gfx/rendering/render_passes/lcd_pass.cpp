#include "rex_engine/gfx/rendering/render_passes/lcd_pass.h"

#include "rex_engine/gfx/system/resource_manager.h"
#include "rex_engine/gfx/system/shader_library.h"
#include "rex_engine/gfx/system/render_context.h"

#include "rex_engine/gfx/core/gpu_alignment.h"
#include "rex_engine/gfx/primitives/quad.h"
#include "rex_engine/memory/pointer_math.h"

#include "rex_engine/filesystem/path.h"

#include "glm/vec2.hpp"

#include "rex_std/stddef.h"

namespace rex
{
	namespace gfx
	{
		namespace
		{
			// The vertex format of the screen quad, used for both its vertices and the input layout. lcd.hlsl's vertex shader input must match it
			constexpr QuadVertexFormat g_screen_quad_vertex_format = QuadVertexFormat::Position2DUv;

			// Layout must match the LcdMetaData cbuffer in lcd.hlsl
			struct LcdMetaData
			{
				glm::vec2 inv_render_target_size;
				u32 sgb_enabled;

				// The shader never reads this. HLSL packs constant buffers in registers of 16 bytes (4 floats)
				// and the members above only fill 12 of them, so this fills up the rest of the register.
				// It's not strictly required, as the metadata has 256 bytes of GPU memory to itself,
				// but it makes the unused bytes visible: a new 4 byte member can take the place of the padding
				u32 padding;
			};

			// Layout must match the LcdRegisters cbuffer in lcd.hlsl
			// Every register gets 4 bytes, so the shader doesn't have to unpack them
			struct LcdRegistersGpu
			{
				u32 lcdc;
				u32 scy;
				u32 scx;
				u32 wy;
				u32 wx;
				u32 bgp;
				u32 obp0;
				u32 obp1;
			};

			// Every slot of registers is a constant buffer of its own, so every slot takes up the constant buffer alignment
			constexpr s32 g_registers_slot_size = g_constant_buffer_alignment;
			static_assert(sizeof(LcdRegistersGpu) <= g_registers_slot_size, "The registers don't fit in a slot");

			// Layout of the GPU memory, everything the pass keeps on the GPU in a single buffer.
			// The constant buffers come first, as they start at a multiple of g_constant_buffer_alignment (256 bytes)
			// The byte address views follow, each starting at a multiple of g_byte_address_view_alignment (16 bytes)
			// with a size that's a multiple of g_byte_address_element_size (4 bytes)
			//
			//     0 - 36863: LcdRegisters, 1 slot of 256 bytes per scanline (the most ranges of scanlines a frame can have)
			// 36864 - 37119: LcdMetaData
			// 37120 - 43263: TileData (6144 bytes, 384 tiles)
			// 43264 - 45311: TileIds (2048 bytes, 2 tile maps)
			// 45312 - 45471: Oam (160 bytes)
			// 45472 - 45831: SgbAttributes (360 bytes, 1 per 8x8 pixel area of the screen)
			constexpr s32 g_registers_offset = 0;
			constexpr s32 g_registers_size = g_registers_slot_size * lcd::g_screen_height_px;
			constexpr s32 g_metadata_offset = align(g_registers_offset + g_registers_size, g_constant_buffer_alignment);
			constexpr s32 g_metadata_size = align(static_cast<s32>(sizeof(LcdMetaData)), g_constant_buffer_alignment);

			// The rest is an exact copy of LcdMemory, uploaded as a single block of bytes.
			// The offsets of its parts come from the struct, so the views always match what gets uploaded
			constexpr s32 g_memory_offset = align(g_metadata_offset + g_metadata_size, g_byte_address_view_alignment);
			constexpr s32 g_memory_size = static_cast<s32>(sizeof(LcdMemory));
			constexpr s32 g_tile_data_offset = g_memory_offset + static_cast<s32>(offsetof(LcdMemory, vram) + offsetof(Vram, tile_blocks));
			constexpr s32 g_tile_data_size = static_cast<s32>(sizeof(Vram::tile_blocks));
			constexpr s32 g_tile_ids_offset = g_memory_offset + static_cast<s32>(offsetof(LcdMemory, vram) + offsetof(Vram, tile_maps));
			constexpr s32 g_tile_ids_size = static_cast<s32>(sizeof(Vram::tile_maps));
			constexpr s32 g_oam_offset = g_memory_offset + static_cast<s32>(offsetof(LcdMemory, oam));
			constexpr s32 g_oam_size = static_cast<s32>(sizeof(Oam));
			constexpr s32 g_sgb_attributes_offset = g_memory_offset + static_cast<s32>(offsetof(LcdMemory, sgb_attributes));
			constexpr s32 g_sgb_attributes_size = static_cast<s32>(sizeof(SgbAttributeMap));
			constexpr s32 g_gpu_memory_size = g_memory_offset + g_memory_size;

			// The views read straight out of the copy of LcdMemory, so its parts have to meet the requirements of a view
			constexpr bool is_valid_view(s32 offset, s32 size)
			{
				return offset % g_byte_address_view_alignment == 0 && size % g_byte_address_element_size == 0;
			}
			static_assert(is_valid_view(g_tile_data_offset, g_tile_data_size), "The tile data can't be read through a byte address view");
			static_assert(is_valid_view(g_tile_ids_offset, g_tile_ids_size), "The tile ids can't be read through a byte address view");
			static_assert(is_valid_view(g_oam_offset, g_oam_size), "OAM can't be read through a byte address view");
			static_assert(is_valid_view(g_sgb_attributes_offset, g_sgb_attributes_size), "The attribute map can't be read through a byte address view");

			// The layout in the comment above
			static_assert(g_metadata_offset == 36864, "The layout of the GPU memory changed: invalid metadata offset. Update the comment above");
			static_assert(g_tile_data_offset == 37120, "The layout of the GPU memory changed: invalid tile data offset. Update the comment above");
			static_assert(g_tile_ids_offset == 43264, "The layout of the GPU memory changed: invalid tile ids offset. Update the comment above");
			static_assert(g_oam_offset == 45312, "The layout of the GPU memory changed: invalid oam offset. Update the comment above");
			static_assert(g_sgb_attributes_offset == 45472, "The layout of the GPU memory changed: invalid sgb attributes offset. Update the comment above");
			static_assert(g_gpu_memory_size == 45832, "The layout of the GPU memory changed: invalid gpu memory size. Update the comment above");

			LcdRegistersGpu to_gpu(const LcdRegisters& registers)
			{
				LcdRegistersGpu gpu{};
				gpu.lcdc = registers.lcdc.to_byte();
				gpu.scy = registers.scy;
				gpu.scx = registers.scx;
				gpu.wy = registers.wy;
				gpu.wx = registers.wx;
				gpu.bgp = registers.bg_palette.to_byte();
				gpu.obp0 = registers.obj_palette0.to_byte();
				gpu.obp1 = registers.obj_palette1.to_byte();
				return gpu;
			}

			// Split a frame up into ranges of scanlines, starting a new range wherever scx changes.
			// The ranges go from top to bottom, the first one starts at the top of the screen.
			// They're allocated with the single frame allocator, so they can't be kept around after rendering
			temp_vector<LcdLineRange> split_into_line_ranges(const LcdFrame& frame)
			{
				temp_vector<LcdLineRange> line_ranges;

				// The single frame allocator doesn't free anything until the end of the frame,
				// so growing the vector would leave its old buffers behind. Allocate enough for every range up front
				line_ranges.reserve(1 + frame.num_scx_overrides());
				line_ranges.push_back(LcdLineRange{ 0, frame.registers() });

				for (s32 i = 0; i < frame.num_scx_overrides(); ++i)
				{
					const LcdScxWrite& write = frame.scx_override(i);

					// Every scanline has at most 1 write, so only a write at the top of the screen shares its scanline with a range, the first one.
					// It replaces the scx the frame starts with
					if (write.line > 0)
					{
						line_ranges.push_back(LcdLineRange{ write.line, frame.registers() });
					}
					line_ranges.back().registers.scx = write.scx;
				}

				return line_ranges;
			}
		}

		LcdPass::LcdPass(const LcdPassCreationInfo& creationInfo)
			: RenderPass(create_desc(creationInfo))
			, m_render_target(creationInfo.render_target)
		{
			REX_ASSERT_X(m_render_target != nullptr, "No render target provided for render pass");

			// Clip space goes from -1 to 1, so a quad of 2x2 covers the entire render target
			m_screen_quad = rsl::make_unique<StaticMesh>(mesh_factory::create_quad(2.0f, 2.0f, g_screen_quad_vertex_format));
			init_gpu_memory();
		}

		void LcdPass::render(RenderContext* renderCtx, const LcdFrame& frame)
		{
			const temp_vector<LcdLineRange> line_ranges = split_into_line_ranges(frame);

			// Everything is uploaded every frame, even if it didn't change. It's less than 9KB for a typical frame
			// and it can't grow with the game, so tracking changes isn't worth it. See the comment of LcdPass for the full reasoning
			upload_memory(renderCtx, frame);
			upload_registers(renderCtx, line_ranges);
			upload_metadata(renderCtx, frame);

			// The GPU memory is read as constant buffers and as byte address buffers in the same draw
			renderCtx->transition_buffer(m_gpu_memory.get(), ResourceState::VertexAndConstantBuffer | ResourceState::PixelShaderResource);

			bind_to(renderCtx);
			renderCtx->set_vertex_buffer(m_screen_quad->vb());
			renderCtx->set_index_buffer(m_screen_quad->ib());

			// Like the LCD, draw the screen top to bottom, setting the registers before every range of scanlines
			// While the LCD is off it doesn't draw anything, so the screen keeps the colour the render target was cleared to
			if (frame.registers().lcdc.lcd_enable)
			{
				for (s32 i = 0; i < line_ranges.size(); ++i)
				{
					const s32 first_line = line_ranges[i].first_line;
					const s32 end_line = i + 1 < line_ranges.size()
						? line_ranges[i + 1].first_line
						: lcd::g_screen_height_px;

					draw_line_range(renderCtx, i, first_line, end_line);
				}
			}

			// Leave the scissor rect covering the entire render target, for whoever draws next
			const f32 width = static_cast<f32>(m_render_target->width());
			const f32 height = static_cast<f32>(m_render_target->height());
			renderCtx->set_scissor_rect(ScissorRect(0.0f, 0.0f, width, height));
		}

		RenderPassDesc LcdPass::create_desc(const LcdPassCreationInfo& creationInfo) const
		{
			RenderPassDesc desc{};
			desc.name = "LCD Pass";

			desc.pso_desc.output_merger.raster_state = gal::instance()->common_raster_state(CommonRasterState::DefaultNoDepth);
			desc.framebuffer_desc.emplace_back(creationInfo.render_target);

			rex::scratch_string engine_shaders = rex::path::join(rex::engine::instance()->engine_root(), "shaders");
			desc.pso_desc.shader_pipeline.vs = shader_lib::instance()->load(rex::path::join(engine_shaders, "lcd.hlsl"), ShaderType::Vertex);
			desc.pso_desc.shader_pipeline.ps = shader_lib::instance()->load(rex::path::join(engine_shaders, "lcd.hlsl"), ShaderType::Pixel);

			desc.pso_desc.input_layout = quad_input_layout(g_screen_quad_vertex_format);

			return desc;
		}

		void LcdPass::init_gpu_memory()
		{
			m_gpu_memory = gal::instance()->create_gpu_buffer(g_gpu_memory_size, "LCD Memory");

			m_tile_data_view = gal::instance()->create_byte_address_view(m_gpu_memory.get(), g_tile_data_offset, g_tile_data_size);
			set("TileData", m_tile_data_view.get());

			m_tile_ids_view = gal::instance()->create_byte_address_view(m_gpu_memory.get(), g_tile_ids_offset, g_tile_ids_size);
			set("TileIds", m_tile_ids_view.get());

			m_oam_view = gal::instance()->create_byte_address_view(m_gpu_memory.get(), g_oam_offset, g_oam_size);
			set("Oam", m_oam_view.get());

			m_sgb_attributes_view = gal::instance()->create_byte_address_view(m_gpu_memory.get(), g_sgb_attributes_offset, g_sgb_attributes_size);
			set("SgbAttributes", m_sgb_attributes_view.get());

			set("LcdMetaData", m_gpu_memory.get(), g_metadata_offset);

			// The slot of a range gets bound before it's drawn, start out pointing at the first slot
			set("LcdRegisters", m_gpu_memory.get(), g_registers_offset);
		}

		void LcdPass::upload_memory(RenderContext* renderCtx, const LcdFrame& frame)
		{
			renderCtx->update_buffer(m_gpu_memory.get(), &frame.memory(), g_memory_size, g_memory_offset);
		}

		void LcdPass::upload_registers(RenderContext* renderCtx, const temp_vector<LcdLineRange>& lineRanges)
		{
			// There's 1 slot per range of scanlines, the slot of a range is bound right before it's drawn
			for (s32 i = 0; i < lineRanges.size(); ++i)
			{
				const LcdRegistersGpu gpu_registers = to_gpu(lineRanges[i].registers);
				renderCtx->update_buffer(m_gpu_memory.get(), &gpu_registers, sizeof(gpu_registers), g_registers_offset + i * g_registers_slot_size);
			}
		}

		void LcdPass::upload_metadata(RenderContext* renderCtx, const LcdFrame& frame)
		{
			LcdMetaData metadata{};
			metadata.inv_render_target_size.x = 1.0f / m_render_target->width();
			metadata.inv_render_target_size.y = 1.0f / m_render_target->height();
			metadata.sgb_enabled = frame.is_sgb_enabled() ? 1 : 0;

			renderCtx->update_buffer(m_gpu_memory.get(), &metadata, sizeof(metadata), g_metadata_offset);
		}

		void LcdPass::draw_line_range(RenderContext* renderCtx, s32 registersSlot, s32 firstLine, s32 endLine)
		{
			// Every scanline covers render target height / screen height rows of pixels
			const f32 width = static_cast<f32>(m_render_target->width());
			const f32 height = static_cast<f32>(m_render_target->height());
			const f32 top = height * firstLine / lcd::g_screen_height_px;
			const f32 bottom = height * endLine / lcd::g_screen_height_px;
			renderCtx->set_scissor_rect(ScissorRect(0.0f, top, width, bottom));

			const u64 registers_address = m_gpu_memory->gpu_address() + g_registers_offset + static_cast<u64>(registersSlot) * g_registers_slot_size;
			renderCtx->bind_constant_buffer(slot("LcdRegisters"), registers_address);

			renderCtx->draw_indexed(m_screen_quad->ib()->count(), 0, 0, 0);
		}
	}
}

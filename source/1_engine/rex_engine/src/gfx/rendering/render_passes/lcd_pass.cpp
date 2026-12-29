#include "rex_engine/gfx/rendering/render_passes/lcd_pass.h"

#include "rex_engine/gfx/system/resource_manager.h"
#include "rex_engine/gfx/system/shader_library.h"
#include "rex_engine/gfx/system/render_context.h"

#include "rex_engine/gfx/core/gpu_alignment.h"
#include "rex_engine/memory/pointer_math.h"

#include "rex_engine/filesystem/path.h"

#include "glm/vec2.hpp"

namespace rex
{
	namespace gfx
	{
		namespace
		{
			// The vertex format of the quad, the input layout and lcd.hlsl's vertex shader input must match it
			constexpr QuadVertexFormat g_quad_vertex_format = QuadVertexFormat::PositionUv;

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
			constexpr s32 g_tile_data_offset = align(g_metadata_offset + g_metadata_size, g_byte_address_view_alignment);
			constexpr s32 g_tile_data_size = align(static_cast<s32>(sizeof(Vram::tile_blocks)), g_byte_address_element_size);
			constexpr s32 g_tile_ids_offset = align(g_tile_data_offset + g_tile_data_size, g_byte_address_view_alignment);
			constexpr s32 g_tile_ids_size = align(static_cast<s32>(sizeof(Vram::tile_maps)), g_byte_address_element_size);
			constexpr s32 g_oam_offset = align(g_tile_ids_offset + g_tile_ids_size, g_byte_address_view_alignment);
			constexpr s32 g_oam_size = align(static_cast<s32>(sizeof(Oam)), g_byte_address_element_size);
			constexpr s32 g_sgb_attributes_offset = align(g_oam_offset + g_oam_size, g_byte_address_view_alignment);
			constexpr s32 g_sgb_attributes_size = align(static_cast<s32>(sizeof(SgbAttributeMap)), g_byte_address_element_size);
			constexpr s32 g_gpu_memory_size = g_sgb_attributes_offset + g_sgb_attributes_size;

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
				gpu.bgp = registers.bgp.to_byte();
				gpu.obp0 = registers.obp0.to_byte();
				gpu.obp1 = registers.obp1.to_byte();
				return gpu;
			}
		}

		LcdPass::LcdPass(const LcdPassCreationInfo& creationInfo)
			: RenderPass(create_desc(creationInfo))
			, m_uploaded_sgb_enabled(false)
			, m_uploaded_registers()
			, m_is_registers_slot_uploaded()
			, m_uploaded_frame(nullptr)
			, m_render_target(creationInfo.render_target)
		{
			REX_ASSERT_X(m_render_target != nullptr, "No render target provided for render pass");

			auto render_ctx = gal::instance()->new_render_ctx(nullptr, "Initialize LCD Pass");
			m_screen_quad = rsl::make_unique<Quad>(render_ctx.get(), g_quad_vertex_format);
			init_gpu_memory();
		}

		void LcdPass::render(RenderContext* renderCtx, LcdFrame& frame)
		{
			// The GPU's copy holds a different frame, so none of it can be reused
			if (&frame != m_uploaded_frame)
			{
				frame.changes().mark_all();
				m_is_registers_slot_uploaded.fill(false);
				m_uploaded_frame = &frame;

				// Force the metadata to be uploaded
				m_uploaded_sgb_enabled = !frame.is_sgb_enabled();
			}

			upload_memory(renderCtx, frame);
			upload_registers(renderCtx, frame);
			upload_metadata(renderCtx, frame);
			frame.changes().clear();

			// The GPU memory is read as constant buffers and as byte address buffers in the same draw
			renderCtx->transition_buffer(m_gpu_memory.get(), ResourceState::VertexAndConstantBuffer | ResourceState::PixelShaderResource);

			bind_to(renderCtx);
			m_screen_quad->bind_to(renderCtx);

			// Like the LCD, draw the screen top to bottom, setting the registers before every range of scanlines
			const s32 num_ranges = frame.num_line_ranges();
			for (s32 i = 0; i < num_ranges; ++i)
			{
				// While the LCD is off it doesn't draw anything, so its scanlines keep the colour the render target was cleared to
				if (!frame.line_range(i).registers.lcdc.lcd_enable)
				{
					continue;
				}

				const s32 first_line = frame.line_range(i).first_line;
				const s32 end_line = i + 1 < num_ranges
					? frame.line_range(i + 1).first_line
					: lcd::g_screen_height_px;

				draw_line_range(renderCtx, i, first_line, end_line);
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

			desc.pso_desc.input_layout = Quad::input_layout(g_quad_vertex_format);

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
			const LcdFrameChanges& changes = frame.changes();

			// Tiles, uploaded as a start tile and a number of tiles
			const u8* tile_data = reinterpret_cast<const u8*>(&frame.vram().tile_blocks);
			for (LcdChangedRange tiles = changes.next_changed_tiles(); tiles.count > 0; tiles = changes.next_changed_tiles(tiles.first + tiles.count))
			{
				const s32 offset = tiles.first * lcd::g_num_bytes_per_tile;
				renderCtx->update_buffer(m_gpu_memory.get(), tile_data + offset, tiles.count * lcd::g_num_bytes_per_tile, g_tile_data_offset + offset);
			}

			// Tile maps, uploaded row by row, only the columns that changed
			// This way a redrawn column only uploads the 2 tiles of every row it touches, instead of every tile in between
			for (s32 map_idx = 0; map_idx < lcd::g_num_bg_maps; ++map_idx)
			{
				const u8* tile_ids = frame.vram().tile_maps[map_idx].tile_ids.data();
				const s32 map_offset = g_tile_ids_offset + map_idx * lcd::g_bg_map_size;
				for (s32 row = 0; row < lcd::g_bg_map_height; ++row)
				{
					const LcdChangedRange columns = changes.changed_tile_ids(map_idx, row);
					if (columns.count > 0)
					{
						const s32 offset = row * lcd::g_bg_map_width + columns.first;
						renderCtx->update_buffer(m_gpu_memory.get(), tile_ids + offset, columns.count, map_offset + offset);
					}
				}
			}

			// OAM, only the entries that changed
			const OamEntry* oam = frame.oam().data();
			for (LcdChangedRange entries = changes.next_changed_oam_entries(0); entries.count > 0; entries = changes.next_changed_oam_entries(entries.first + entries.count))
			{
				const s32 offset = entries.first * static_cast<s32>(sizeof(OamEntry));
				renderCtx->update_buffer(m_gpu_memory.get(), oam + entries.first, entries.count * static_cast<s32>(sizeof(OamEntry)), g_oam_offset + offset);
			}

			// The attribute map only changes when the game sends a palette command, so it's uploaded as a whole
			if (changes.sgb_attributes_changed())
			{
				renderCtx->update_buffer(m_gpu_memory.get(), frame.sgb_attributes().data(), static_cast<s32>(sizeof(SgbAttributeMap)), g_sgb_attributes_offset);
			}
		}

		void LcdPass::upload_registers(RenderContext* renderCtx, const LcdFrame& frame)
		{
			for (s32 i = 0; i < frame.num_line_ranges(); ++i)
			{
				const LcdRegisters& registers = frame.line_range(i).registers;
				if (m_is_registers_slot_uploaded[i] && m_uploaded_registers[i] == registers)
				{
					continue;
				}

				const LcdRegistersGpu gpu_registers = to_gpu(registers);
				renderCtx->update_buffer(m_gpu_memory.get(), &gpu_registers, sizeof(gpu_registers), g_registers_offset + i * g_registers_slot_size);

				m_uploaded_registers[i] = registers;
				m_is_registers_slot_uploaded[i] = true;
			}
		}

		void LcdPass::upload_metadata(RenderContext* renderCtx, const LcdFrame& frame)
		{
			if (frame.is_sgb_enabled() == m_uploaded_sgb_enabled)
			{
				return;
			}

			LcdMetaData metadata{};
			metadata.inv_render_target_size.x = 1.0f / m_render_target->width();
			metadata.inv_render_target_size.y = 1.0f / m_render_target->height();
			metadata.sgb_enabled = frame.is_sgb_enabled() ? 1 : 0;

			renderCtx->update_buffer(m_gpu_memory.get(), &metadata, sizeof(metadata), g_metadata_offset);
			m_uploaded_sgb_enabled = frame.is_sgb_enabled();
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

			m_screen_quad->draw(renderCtx);
		}
	}
}

#include "rex_engine/gfx/rendering/render_passes/lcd_pass.h"

#include "rex_engine/gfx/system/resource_manager.h"
#include "rex_engine/gfx/system/shader_library.h"
#include "rex_engine/gfx/system/render_context.h"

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

			// A constant buffer can only be bound at a multiple of 256 bytes, so every slot of registers takes up 256 bytes
			constexpr s32 g_registers_slot_size = 256;
			static_assert(sizeof(LcdRegistersGpu) <= g_registers_slot_size, "The registers don't fit in a slot");

			// Where the tile maps start in video memory, in bytes from $8000
			constexpr s32 g_tile_maps_offset = lcd::g_num_vram_tiles * lcd::g_num_bytes_per_tile;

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
			m_quad = rsl::make_unique<Quad>(render_ctx.get(), g_quad_vertex_format);
			init_gpu_memory(render_ctx.get());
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

			renderCtx->transition_buffer(m_vram_gpu.get(), ResourceState::PixelShaderResource);
			renderCtx->transition_buffer(m_oam_gpu.get(), ResourceState::PixelShaderResource);
			renderCtx->transition_buffer(m_sgb_attributes_gpu.get(), ResourceState::PixelShaderResource);
			renderCtx->transition_buffer(m_metadata_cb.get(), ResourceState::VertexAndConstantBuffer);
			renderCtx->transition_buffer(m_registers_cb.get(), ResourceState::VertexAndConstantBuffer);

			bind_to(renderCtx);
			m_quad->bind_to(renderCtx);

			// Like the LCD, draw the screen top to bottom, setting the registers before every range of scanlines
			const s32 num_ranges = frame.num_line_ranges();
			for (s32 i = 0; i < num_ranges; ++i)
			{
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

			desc.pso_desc.output_merger.raster_state = gal::instance()->common_raster_state(CommonRasterState::DefaultDepth);
			desc.framebuffer_desc.emplace_back(creationInfo.render_target);

			rex::scratch_string engine_shaders = rex::path::join(rex::engine::instance()->engine_root(), "shaders");
			desc.pso_desc.shader_pipeline.vs = shader_lib::instance()->load(rex::path::join(engine_shaders, "lcd.hlsl"), ShaderType::Vertex);
			desc.pso_desc.shader_pipeline.ps = shader_lib::instance()->load(rex::path::join(engine_shaders, "lcd.hlsl"), ShaderType::Pixel);

			desc.pso_desc.input_layout = Quad::input_layout(g_quad_vertex_format);

			return desc;
		}

		void LcdPass::init_gpu_memory(RenderContext* /*renderCtx*/)
		{
			m_vram_gpu = gal::instance()->create_unordered_access_buffer(sizeof(Vram));
			set("Vram", m_vram_gpu.get());

			m_oam_gpu = gal::instance()->create_unordered_access_buffer(sizeof(Oam));
			set("Oam", m_oam_gpu.get());

			m_sgb_attributes_gpu = gal::instance()->create_unordered_access_buffer(sizeof(SgbAttributeMap));
			set("SgbAttributes", m_sgb_attributes_gpu.get());

			m_metadata_cb = gal::instance()->create_constant_buffer(sizeof(LcdMetaData), "LCD Meta Data");
			set("LcdMetaData", m_metadata_cb.get());

			// The slot of a range gets bound before it's drawn, start out pointing at the first slot
			m_registers_cb = gal::instance()->create_constant_buffer(g_registers_slot_size * lcd::g_screen_height_px, "LCD Registers");
			set("LcdRegisters", m_registers_cb.get());
		}

		void LcdPass::upload_memory(RenderContext* renderCtx, const LcdFrame& frame)
		{
			const LcdFrameChanges& changes = frame.changes();
			const u8* vram = reinterpret_cast<const u8*>(&frame.vram());

			// Tiles, uploaded as a start tile and a number of tiles
			for (LcdChangedRange tiles = changes.next_changed_tiles(0); tiles.count > 0; tiles = changes.next_changed_tiles(tiles.first + tiles.count))
			{
				const s32 offset = tiles.first * lcd::g_num_bytes_per_tile;
				renderCtx->update_buffer(m_vram_gpu.get(), vram + offset, tiles.count * lcd::g_num_bytes_per_tile, offset);
			}

			// Tile maps, uploaded row by row, only the columns that changed
			// This way a redrawn column only uploads the 2 tiles of every row it touches, instead of every tile in between
			for (s32 map_idx = 0; map_idx < lcd::g_num_bg_maps; ++map_idx)
			{
				for (s32 row = 0; row < lcd::g_bg_map_height; ++row)
				{
					const LcdChangedRange columns = changes.changed_tile_ids(map_idx, row);
					if (columns.count > 0)
					{
						const s32 offset = g_tile_maps_offset + map_idx * lcd::g_bg_map_size + row * lcd::g_bg_map_width + columns.first;
						renderCtx->update_buffer(m_vram_gpu.get(), vram + offset, columns.count, offset);
					}
				}
			}

			// OAM, only the entries that changed
			const OamEntry* oam = frame.oam().data();
			for (LcdChangedRange entries = changes.next_changed_oam_entries(0); entries.count > 0; entries = changes.next_changed_oam_entries(entries.first + entries.count))
			{
				const s32 offset = entries.first * static_cast<s32>(sizeof(OamEntry));
				renderCtx->update_buffer(m_oam_gpu.get(), oam + entries.first, entries.count * static_cast<s32>(sizeof(OamEntry)), offset);
			}

			// The attribute map only changes when the game sends a palette command, so it's uploaded as a whole
			if (changes.sgb_attributes_changed())
			{
				renderCtx->update_buffer(m_sgb_attributes_gpu.get(), frame.sgb_attributes().data(), static_cast<s32>(sizeof(SgbAttributeMap)));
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
				renderCtx->update_buffer(m_registers_cb.get(), &gpu_registers, sizeof(gpu_registers), i * g_registers_slot_size);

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

			renderCtx->update_buffer(m_metadata_cb.get(), &metadata, sizeof(metadata));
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

			const u64 registers_address = m_registers_cb->gpu_address() + static_cast<u64>(registersSlot) * g_registers_slot_size;
			renderCtx->bind_constant_buffer(slot("LcdRegisters"), registers_address);

			m_quad->draw(renderCtx);
		}
	}
}

#include "rex_engine/gfx/rendering/lcd_frame.h"

#include "rex_std/memory.h"

namespace rex
{
	namespace gfx
	{
		LcdFrame::LcdFrame()
			: m_memory()
			, m_sgb_enabled(false)
			, m_registers()
			, m_scx_writes()
			, m_num_scx_writes(0)
		{
			// All of the memory is made up of plain bytes
			rsl::memset(&m_memory, 0, sizeof(m_memory));
		}

		void LcdFrame::begin_frame()
		{
			m_num_scx_writes = 0;
		}

		void LcdFrame::write_tile_data(s32 offset, const u8* data, s32 size)
		{
			REX_ASSERT_X(offset >= 0 && size >= 0 && offset + size <= lcd::g_tile_data_size, "Writing outside of tile data");

			// The tile blocks follow each other, so all tiles can be treated as 1 array of bytes
			u8* tile_data = reinterpret_cast<u8*>(m_memory.vram.tile_blocks.data());
			rsl::memcpy(tile_data + offset, data, size);
		}

		void LcdFrame::fill_tile_data(s32 offset, u8 value, s32 size)
		{
			REX_ASSERT_X(offset >= 0 && size >= 0 && offset + size <= lcd::g_tile_data_size, "Filling outside of tile data");

			u8* tile_data = reinterpret_cast<u8*>(m_memory.vram.tile_blocks.data());
			rsl::memset(tile_data + offset, value, size);
		}

		void LcdFrame::write_tile_ids(s32 mapIdx, s32 offset, const u8* tileIds, s32 count)
		{
			REX_ASSERT_X(mapIdx >= 0 && mapIdx < lcd::g_num_bg_maps, "Tile map {} doesn't exist", mapIdx);
			REX_ASSERT_X(offset >= 0 && count >= 0 && offset + count <= lcd::g_bg_map_size, "Writing outside of tile map {}", mapIdx);

			rsl::memcpy(m_memory.vram.tile_maps[mapIdx].tile_ids.data() + offset, tileIds, count);
		}

		void LcdFrame::fill_tile_ids(s32 mapIdx, s32 offset, u8 tileId, s32 count)
		{
			REX_ASSERT_X(mapIdx >= 0 && mapIdx < lcd::g_num_bg_maps, "Tile map {} doesn't exist", mapIdx);
			REX_ASSERT_X(offset >= 0 && count >= 0 && offset + count <= lcd::g_bg_map_size, "Filling outside of tile map {}", mapIdx);

			rsl::memset(m_memory.vram.tile_maps[mapIdx].tile_ids.data() + offset, tileId, count);
		}

		void LcdFrame::write_oam(s32 firstEntryIdx, const OamEntry* entries, s32 count)
		{
			REX_ASSERT_X(firstEntryIdx >= 0 && count >= 0 && firstEntryIdx + count <= lcd::g_num_oam_entries, "Writing outside of OAM");

			rsl::memcpy(m_memory.oam.data() + firstEntryIdx, entries, count * sizeof(OamEntry));
		}

		void LcdFrame::write_sgb_attribute(s32 areaIdx, u8 palette)
		{
			REX_ASSERT_X(areaIdx >= 0 && areaIdx < sgb::g_attribute_map_size, "8x8 pixel area {} is outside of the attribute map", areaIdx);
			REX_ASSERT_X(palette < sgb::g_num_palettes, "Palette {} doesn't exist on a Super Game Boy", palette);

			m_memory.sgb_attributes[areaIdx] = palette;
		}

		void LcdFrame::enable_sgb()
		{
			m_sgb_enabled = true;
		}
		void LcdFrame::disable_sgb()
		{
			m_sgb_enabled = false;
		}

		void LcdFrame::set_registers(LcdRegisters registers)
		{
			m_registers = registers;
		}

		void LcdFrame::write_scx_at_line(s32 line, u8 scx)
		{
			REX_ASSERT_X(line >= 0 && line < lcd::g_screen_height_px, "scx written at scanline {}, which is outside of the screen", line);

			const auto begin = m_scx_writes.begin();
			const auto end = begin + m_num_scx_writes;

			// Walk back from the end, past every entry further down the screen.
			// The new entry belongs at insert_it, right after the last entry that's at this line or above it
			// we cannot start moving elements here already as it's possible the line in question is already in the array
			// meaning we should override existing entries rather than adding a new one
			auto insert_it = end;
			while (insert_it != begin && (insert_it - 1)->line > line)
			{
				--insert_it;
			}

			// The line already has an entry, the new value replaces it.
			// This keeps it at 1 entry per scanline, so they always fit in the array
			if (insert_it != begin && (insert_it - 1)->line == line)
			{
				(insert_it - 1)->scx = scx;
				return;
			}

			// Make room by moving the entries further down the screen 1 place, starting with the last one
			for (auto it = end; it != insert_it; --it)
			{
				*it = *(it - 1);
			}

			*insert_it = LcdScxWrite{ static_cast<u8>(line), scx };
			++m_num_scx_writes;
		}

		const LcdMemory& LcdFrame::memory() const
		{
			return m_memory;
		}
		bool LcdFrame::is_sgb_enabled() const
		{
			return m_sgb_enabled;
		}
		LcdRegisters LcdFrame::registers() const
		{
			return m_registers;
		}
		s32 LcdFrame::num_scx_overrides() const
		{
			return m_num_scx_writes;
		}
		const LcdScxWrite& LcdFrame::scx_override(s32 idx) const
		{
			REX_ASSERT_X(idx >= 0 && idx < m_num_scx_writes, "Write {} to scx doesn't exist", idx);
			return m_scx_writes[idx];
		}
	}
}

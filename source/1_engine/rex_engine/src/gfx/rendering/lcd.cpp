#include "rex_engine/gfx/rendering/lcd.h"

#include "rex_std/memory.h"

namespace rex
{
	namespace gfx
	{
		Lcd::Lcd()
			: m_memory()
			, m_sgb_enabled(false)
			, m_registers()
			, m_scx_writes()
			, m_num_scx_writes(0)
		{
			// All of the memory is made up of plain bytes
			rsl::memset(&m_memory, 0, sizeof(m_memory));
		}

		void Lcd::begin_frame()
		{
			m_num_scx_writes = 0;
		}

		void Lcd::write_tile_data(s32 offsetInVram, const u8* data, s32 size)
		{
			REX_ASSERT_X(offsetInVram >= 0 && size >= 0 && offsetInVram + size <= lcd::g_tile_data_size, "Writing outside of tile data, {} bytes to offset {:#06x}", size, offsetInVram);
			rsl::memcpy(vram_bytes() + offsetInVram, data, size);
		}

		void Lcd::fill_tile_data(s32 offsetInVram, u8 value, s32 size)
		{
			REX_ASSERT_X(offsetInVram >= 0 && size >= 0 && offsetInVram + size <= lcd::g_tile_data_size, "Filling outside of tile data, {} bytes at offset {:#06x}", size, offsetInVram);
			rsl::memset(vram_bytes() + offsetInVram, value, size);
		}

		void Lcd::write_tile_ids(s32 offsetInVram, const TileID* tileIds, s32 count)
		{
			REX_ASSERT_X(offsetInVram >= lcd::g_tile_data_size && count >= 0 && offsetInVram + count <= lcd::g_vram_size, "Writing outside of the tile maps, {} tile ids to offset {:#06x}", count, offsetInVram);
			rsl::memcpy(vram_bytes() + offsetInVram, tileIds, count);
		}

		void Lcd::fill_tile_ids(s32 offsetInVram, TileID tileId, s32 count)
		{
			REX_ASSERT_X(offsetInVram >= lcd::g_tile_data_size && count >= 0 && offsetInVram + count <= lcd::g_vram_size, "Filling outside of the tile maps, {} tile ids at offset {:#06x}", count, offsetInVram);
			rsl::memset(vram_bytes() + offsetInVram, tileId, count);
		}

		void Lcd::clear_vram()
		{
			rsl::memset(vram_bytes(), 0, lcd::g_vram_size);
		}

		OamEntry Lcd::oam_entry(s32 entryIdx) const
		{
			REX_ASSERT_X(entryIdx >= 0 && entryIdx < lcd::g_num_oam_entries, "Entry {} doesn't exist in OAM", entryIdx);
			return m_memory.oam[entryIdx];
		}
		void Lcd::write_oam_entry(s32 entryIdx, const OamEntry& entry)
		{
			REX_ASSERT_X(entryIdx >= 0 && entryIdx < lcd::g_num_oam_entries, "Entry {} doesn't exist in OAM", entryIdx);
			m_memory.oam[entryIdx] = entry;
		}
		void Lcd::write_oam_entry_y(s32 entryIdx, u8 y)
		{
			OamEntry entry = oam_entry(entryIdx);
			entry.y = y;
			write_oam_entry(entryIdx, entry);
		}
		void Lcd::write_oam_entry_position(s32 entryIdx, u8 x, u8 y)
		{
			OamEntry entry = oam_entry(entryIdx);
			entry.x = x;
			entry.y = y;
			write_oam_entry(entryIdx, entry);
		}
		void Lcd::translate_oam_entry(s32 entryIdx, s32 dx, s32 dy)
		{
			OamEntry entry = oam_entry(entryIdx);
			entry.x = static_cast<u8>(entry.x + dx);
			entry.y = static_cast<u8>(entry.y + dy);
			write_oam_entry(entryIdx, entry);
		}
		void Lcd::copy_oam_entries(s32 dstEntryIdx, s32 srcEntryIdx, s32 count)
		{
			REX_ASSERT_X(count >= 0 && dstEntryIdx >= 0 && srcEntryIdx >= 0 && dstEntryIdx + count <= lcd::g_num_oam_entries && srcEntryIdx + count <= lcd::g_num_oam_entries,
				"Copying {} OAM entries from entry {} to entry {} goes outside of OAM", count, srcEntryIdx, dstEntryIdx);

			// memmove instead of memcpy, as the source and destination can overlap
			rsl::memmove(m_memory.oam.data() + dstEntryIdx, m_memory.oam.data() + srcEntryIdx, count * sizeof(OamEntry));
		}
		void Lcd::clear_sprites()
		{
			m_memory.oam.fill(OamEntry{ 0, 0, 0, 0 });
		}
		void Lcd::hide_sprites()
		{
			// The first Y that's below the screen, 160
			constexpr u8 y_below_screen = static_cast<u8>(lcd::g_screen_height_px + lcd::g_oam_y_offset);
			for (OamEntry& sprite : m_memory.oam)
			{
				sprite.y = y_below_screen;
			}
		}

		void Lcd::enable_sgb()
		{
			m_sgb_enabled = true;
		}
		void Lcd::disable_sgb()
		{
			m_sgb_enabled = false;
		}

		void Lcd::write_sgb_attribute(s32 x, s32 y, u8 palette)
		{
			REX_ASSERT_X(x >= 0 && x < sgb::g_attribute_map_width && y >= 0 && y < sgb::g_attribute_map_height, "8x8 pixel area ({}, {}) is outside of the attribute map", x, y);
			REX_ASSERT_X(palette < sgb::g_num_palettes, "Palette {} doesn't exist on a Super Game Boy", palette);

			m_memory.sgb_attributes[y * sgb::g_attribute_map_width + x] = palette;
		}

		void Lcd::set_registers(LcdRegisters registers)
		{
			m_registers = registers;
		}

		void Lcd::set_bg_scroll_x(u8 scx)
		{
			m_registers.scx = scx;
		}
		void Lcd::set_bg_scroll_y(u8 scy)
		{
			m_registers.scy = scy;
		}
		void Lcd::scroll_bg_x(s32 dx)
		{
			m_registers.scx = static_cast<u8>(m_registers.scx + dx);
		}
		void Lcd::scroll_bg_y(s32 dy)
		{
			m_registers.scy = static_cast<u8>(m_registers.scy + dy);
		}
		void Lcd::set_window_y(u8 wy)
		{
			m_registers.wy = wy;
		}
		void Lcd::hide_window()
		{
			// The first scanline below the screen, 144
			set_window_y(static_cast<u8>(lcd::g_screen_height_px));
		}
		void Lcd::disable_lcd()
		{
			m_registers.lcdc.lcd_enable = false;
		}
		void Lcd::enable_lcd()
		{
			m_registers.lcdc.lcd_enable = true;
		}

		void Lcd::write_scx_at_line(s32 line, u8 scx)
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

		const LcdMemory& Lcd::memory() const
		{
			return m_memory;
		}
		bool Lcd::is_sgb_enabled() const
		{
			return m_sgb_enabled;
		}
		LcdRegisters Lcd::registers() const
		{
			return m_registers;
		}
		s32 Lcd::num_scx_overrides() const
		{
			return m_num_scx_writes;
		}
		const LcdScxWrite& Lcd::scx_override(s32 idx) const
		{
			REX_ASSERT_X(idx >= 0 && idx < m_num_scx_writes, "Write {} to scx doesn't exist", idx);
			return m_scx_writes[idx];
		}

		u8* Lcd::vram_bytes()
		{
			return reinterpret_cast<u8*>(&m_memory.vram);
		}
	}
}

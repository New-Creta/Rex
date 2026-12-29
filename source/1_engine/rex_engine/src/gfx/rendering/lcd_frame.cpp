#include "rex_engine/gfx/rendering/lcd_frame.h"

#include "rex_std/memory.h"

namespace rex
{
	namespace gfx
	{
		LcdFrame::LcdFrame()
			: m_memory()
			, m_sgb_enabled(false)
			, m_line_ranges()
			, m_num_line_ranges(1)
		{
			// All of the memory is made up of plain bytes
			rsl::memset(&m_memory, 0, sizeof(m_memory));

			// A single range covering the entire screen, with the LCD turned off
			m_line_ranges[0] = LcdLineRange{ 0, LcdRegisters{} };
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

		void LcdFrame::set_sgb_enabled(bool enabled)
		{
			m_sgb_enabled = enabled;
		}

		void LcdFrame::set_line_ranges(const LcdLineRange* ranges, s32 count)
		{
			REX_ASSERT_X(count > 0 && count <= lcd::g_screen_height_px, "A frame needs between 1 and {} ranges of scanlines, got {}", lcd::g_screen_height_px, count);
			REX_ASSERT_X(ranges[0].first_line == 0, "The first range of scanlines has to start at the top of the screen");

			for (s32 i = 0; i < count; ++i)
			{
				REX_ASSERT_X(i == 0 || ranges[i].first_line > ranges[i - 1].first_line, "Ranges of scanlines need to be in increasing order");
				REX_ASSERT_X(ranges[i].first_line < lcd::g_screen_height_px, "Range of scanlines starts below the screen");
				m_line_ranges[i] = ranges[i];
			}
			m_num_line_ranges = count;
		}

		const LcdMemory& LcdFrame::memory() const
		{
			return m_memory;
		}
		bool LcdFrame::is_sgb_enabled() const
		{
			return m_sgb_enabled;
		}
		s32 LcdFrame::num_line_ranges() const
		{
			return m_num_line_ranges;
		}
		const LcdLineRange& LcdFrame::line_range(s32 idx) const
		{
			REX_ASSERT_X(idx >= 0 && idx < m_num_line_ranges, "Range of scanlines {} doesn't exist", idx);
			return m_line_ranges[idx];
		}
	}
}

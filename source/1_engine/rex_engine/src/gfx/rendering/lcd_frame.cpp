#include "rex_engine/gfx/rendering/lcd_frame.h"

#include "rex_std/algorithm.h"

namespace rex
{
	namespace gfx
	{
		namespace
		{
			// Find the first run of set flags, starting the search at an index
			template <s32 Size>
			LcdChangedRange next_run(const rsl::array<bool, Size>& flags, s32 from)
			{
				s32 first = from;
				while (first < Size && !flags[first])
				{
					++first;
				}

				s32 end = first;
				while (end < Size && flags[end])
				{
					++end;
				}

				return LcdChangedRange{ first, end - first };
			}
		}

		// ---------------------------------
		// LcdFrameChanges
		// ---------------------------------
		LcdFrameChanges::LcdFrameChanges()
			: m_tiles()
			, m_tile_map_rows()
			, m_oam_entries()
			, m_sgb_attributes(false)
		{
			mark_all();
		}

		void LcdFrameChanges::mark_tile(s32 tileIdx)
		{
			REX_ASSERT_X(tileIdx >= 0 && tileIdx < lcd::g_num_vram_tiles, "Tile {} is outside of video memory", tileIdx);
			m_tiles[tileIdx] = true;
		}
		void LcdFrameChanges::mark_tile_id(s32 mapIdx, s32 row, s32 column)
		{
			REX_ASSERT_X(mapIdx >= 0 && mapIdx < lcd::g_num_bg_maps && row >= 0 && row < lcd::g_bg_map_height && column >= 0 && column < lcd::g_bg_map_width,
				"Tile ({}, {}) of tile map {} is outside of the tile map", column, row, mapIdx);

			RowChanges& changes = m_tile_map_rows[mapIdx * lcd::g_bg_map_height + row];
			if (changes.begin == changes.end)
			{
				changes.begin = static_cast<s8>(column);
				changes.end = static_cast<s8>(column + 1);
				return;
			}

			changes.begin = rsl::min(changes.begin, static_cast<s8>(column));
			changes.end = rsl::max(changes.end, static_cast<s8>(column + 1));
		}
		void LcdFrameChanges::mark_oam_entry(s32 entryIdx)
		{
			REX_ASSERT_X(entryIdx >= 0 && entryIdx < lcd::g_num_oam_entries, "OAM entry {} doesn't exist", entryIdx);
			m_oam_entries[entryIdx] = true;
		}
		void LcdFrameChanges::mark_sgb_attributes()
		{
			m_sgb_attributes = true;
		}
		void LcdFrameChanges::mark_all()
		{
			m_tiles.fill(true);
			m_tile_map_rows.fill(RowChanges{ 0, static_cast<s8>(lcd::g_bg_map_width) });
			m_oam_entries.fill(true);
			m_sgb_attributes = true;
		}
		void LcdFrameChanges::clear()
		{
			m_tiles.fill(false);
			m_tile_map_rows.fill(RowChanges{ 0, 0 });
			m_oam_entries.fill(false);
			m_sgb_attributes = false;
		}

		LcdChangedRange LcdFrameChanges::next_changed_tiles(s32 fromTileIdx) const
		{
			return next_run(m_tiles, fromTileIdx);
		}
		LcdChangedRange LcdFrameChanges::next_changed_oam_entries(s32 fromEntryIdx) const
		{
			return next_run(m_oam_entries, fromEntryIdx);
		}
		LcdChangedRange LcdFrameChanges::changed_tile_ids(s32 mapIdx, s32 row) const
		{
			const RowChanges& changes = m_tile_map_rows[mapIdx * lcd::g_bg_map_height + row];
			return LcdChangedRange{ changes.begin, changes.end - changes.begin };
		}
		bool LcdFrameChanges::sgb_attributes_changed() const
		{
			return m_sgb_attributes;
		}

		// ---------------------------------
		// LcdFrame
		// ---------------------------------
		LcdFrame::LcdFrame()
			: m_vram()
			, m_oam()
			, m_sgb_attributes()
			, m_sgb_enabled(false)
			, m_line_ranges()
			, m_num_line_ranges(1)
			, m_changes()
		{
			for (TileBlock& block : m_vram.tile_blocks)
			{
				for (Tile& tile : block.tiles)
				{
					tile.bytes.fill(0);
				}
			}
			for (TileMap& map : m_vram.tile_maps)
			{
				map.tile_ids.fill(0);
			}
			m_oam.fill(OamEntry{ 0, 0, 0, 0 });
			m_sgb_attributes.fill(0);

			// A single range covering the entire screen, with the LCD turned off
			m_line_ranges[0] = LcdLineRange{ 0, LcdRegisters{} };
		}

		void LcdFrame::write_tile_data(s32 offset, const u8* data, s32 size)
		{
			constexpr s32 tile_data_size = lcd::g_num_vram_tiles * lcd::g_num_bytes_per_tile;
			REX_ASSERT_X(offset >= 0 && size >= 0 && offset + size <= tile_data_size, "Writing outside of tile data");

			// The tile blocks follow each other, so all tiles can be treated as 1 array of bytes
			u8* tile_data = reinterpret_cast<u8*>(m_vram.tile_blocks.data());
			for (s32 i = 0; i < size; ++i)
			{
				u8& dst = tile_data[offset + i];
				if (dst != data[i])
				{
					dst = data[i];
					m_changes.mark_tile((offset + i) / lcd::g_num_bytes_per_tile);
				}
			}
		}

		void LcdFrame::fill_tile_data(s32 offset, u8 value, s32 size)
		{
			constexpr s32 tile_data_size = lcd::g_num_vram_tiles * lcd::g_num_bytes_per_tile;
			REX_ASSERT_X(offset >= 0 && size >= 0 && offset + size <= tile_data_size, "Filling outside of tile data");

			u8* tile_data = reinterpret_cast<u8*>(m_vram.tile_blocks.data());
			for (s32 i = offset; i < offset + size; ++i)
			{
				if (tile_data[i] != value)
				{
					tile_data[i] = value;
					m_changes.mark_tile(i / lcd::g_num_bytes_per_tile);
				}
			}
		}

		void LcdFrame::fill_tile_ids(s32 mapIdx, s32 offset, u8 tileId, s32 count)
		{
			REX_ASSERT_X(mapIdx >= 0 && mapIdx < lcd::g_num_bg_maps, "Tile map {} doesn't exist", mapIdx);
			REX_ASSERT_X(offset >= 0 && count >= 0 && offset + count <= lcd::g_bg_map_size, "Filling outside of tile map {}", mapIdx);

			rsl::array<u8, lcd::g_bg_map_size>& tile_ids = m_vram.tile_maps[mapIdx].tile_ids;
			for (s32 i = offset; i < offset + count; ++i)
			{
				if (tile_ids[i] != tileId)
				{
					tile_ids[i] = tileId;
					m_changes.mark_tile_id(mapIdx, i / lcd::g_bg_map_width, i % lcd::g_bg_map_width);
				}
			}
		}

		void LcdFrame::write_tile_ids(s32 mapIdx, s32 offset, const u8* tileIds, s32 count)
		{
			REX_ASSERT_X(mapIdx >= 0 && mapIdx < lcd::g_num_bg_maps, "Tile map {} doesn't exist", mapIdx);
			REX_ASSERT_X(offset >= 0 && count >= 0 && offset + count <= lcd::g_bg_map_size, "Writing outside of tile map {}", mapIdx);

			rsl::array<u8, lcd::g_bg_map_size>& tile_ids = m_vram.tile_maps[mapIdx].tile_ids;
			for (s32 i = 0; i < count; ++i)
			{
				const s32 idx = offset + i;
				if (tile_ids[idx] != tileIds[i])
				{
					tile_ids[idx] = tileIds[i];
					m_changes.mark_tile_id(mapIdx, idx / lcd::g_bg_map_width, idx % lcd::g_bg_map_width);
				}
			}
		}

		void LcdFrame::write_oam(s32 firstEntryIdx, const OamEntry* entries, s32 count)
		{
			REX_ASSERT_X(firstEntryIdx >= 0 && count >= 0 && firstEntryIdx + count <= lcd::g_num_oam_entries, "Writing outside of OAM");

			for (s32 i = 0; i < count; ++i)
			{
				OamEntry& dst = m_oam[firstEntryIdx + i];
				const OamEntry& src = entries[i];
				if (dst != src)
				{
					dst = src;
					m_changes.mark_oam_entry(firstEntryIdx + i);
				}
			}
		}

		void LcdFrame::write_sgb_attribute(s32 areaIdx, u8 palette)
		{
			REX_ASSERT_X(areaIdx >= 0 && areaIdx < sgb::g_attribute_map_size, "8x8 pixel area {} is outside of the attribute map", areaIdx);
			REX_ASSERT_X(palette < sgb::g_num_palettes, "Palette {} doesn't exist on a Super Game Boy", palette);

			if (m_sgb_attributes[areaIdx] != palette)
			{
				m_sgb_attributes[areaIdx] = palette;
				m_changes.mark_sgb_attributes();
			}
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

		const Vram& LcdFrame::vram() const
		{
			return m_vram;
		}
		const Oam& LcdFrame::oam() const
		{
			return m_oam;
		}
		const SgbAttributeMap& LcdFrame::sgb_attributes() const
		{
			return m_sgb_attributes;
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

		const LcdFrameChanges& LcdFrame::changes() const
		{
			return m_changes;
		}
		LcdFrameChanges& LcdFrame::changes()
		{
			return m_changes;
		}
	}
}

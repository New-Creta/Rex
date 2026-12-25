#include "pokemon/system/hardware.h"

#include "rex_engine/diagnostics/assert.h"

#include "rex_std/algorithm.h"

namespace pokemon
{
	namespace
	{
		// Convert a character to its tile id, see constants/charmap.asm
		u8 char_to_tile(char c)
		{
			if (c >= 'A' && c <= 'Z') return static_cast<u8>(0x80 + (c - 'A'));
			if (c >= 'a' && c <= 'z') return static_cast<u8>(0xA0 + (c - 'a'));
			if (c == ' ') return constants::chars::space;

			REX_ASSERT("Character '{}' is not in the charmap", c);
			return constants::chars::space;
		}

		// Split a run of tile ids starting at a video memory offset in 0x1800-0x1FFF into the part in vBGMap0 and the part in vBGMap1.
		// Calls func(mapIdx, offset in the map, count) for every part, in order
		template <typename Func>
		void for_each_tile_map_part(s32 dstOffsetInVram, s32 count, Func&& func)
		{
			// Offset from the start of the first tile map, the second map follows it directly
			s32 offset = dstOffsetInVram - vram::vBGMap0;
			const s32 end = offset + count;
			while (offset < end)
			{
				const s32 map_idx = offset / rex::gfx::lcd::g_bg_map_size;
				const s32 offset_in_map = offset % rex::gfx::lcd::g_bg_map_size;
				const s32 part_count = rsl::min(end - offset, rex::gfx::lcd::g_bg_map_size - offset_in_map);
				func(map_idx, offset_in_map, part_count);
				offset += part_count;
			}
		}
	}

	Hardware::Hardware()
		: m_registers()
		, m_hscx(0)
		, m_hscy(0)
		, m_hwy(0)
		, m_bg_map_transfer_dest(vram::vBGMap0)
		, m_oam_data()
		, m_tilemap()
		, m_tilemap_backup()
		, m_tilemap_backup2()
		, m_lcd()
		, m_raster_writes()
	{
		m_oam_data.fill(rex::gfx::OamEntry{ 0, 0, 0, 0 });
		m_tilemap.fill(0);
		m_tilemap_backup.fill(0);
		m_tilemap_backup2.fill(0);

		// The LcdFrame starts out with all of its memory cleared, only its registers need setting
		end_frame();
	}

	Hardware::Registers& Hardware::registers()
	{
		return m_registers;
	}
	const Hardware::Registers& Hardware::registers() const
	{
		return m_registers;
	}

	// ---------------------------------
	// HRAM used by the VBlank handler
	// ---------------------------------
	void Hardware::set_bg_scroll_x(u8 scx)
	{
		m_hscx = scx;
	}
	void Hardware::set_bg_scroll_y(u8 scy)
	{
		m_hscy = scy;
	}
	void Hardware::scroll_bg_x(s32 dx)
	{
		m_hscx = static_cast<u8>(m_hscx + dx);
	}
	void Hardware::scroll_bg_y(s32 dy)
	{
		m_hscy = static_cast<u8>(m_hscy + dy);
	}
	void Hardware::set_window_y(u8 wy)
	{
		m_hwy = wy;
	}
	void Hardware::hide_window()
	{
		// The first line below the screen, 144
		set_window_y(static_cast<u8>(rex::gfx::lcd::g_screen_height_px));
	}

	void Hardware::set_bg_map_transfer_dest(u16 dstOffsetInVram)
	{
		// transfer_bg_map writes 18 rows of 20 tile ids, every row starting a bg map row (32 tile ids) further.
		// The end of the last row has to stay within the tile maps, it's allowed to run from vBGMap0 into vBGMap1
		const s32 end = dstOffsetInVram + (constants::g_screen_height_in_tiles - 1) * g_bg_map_width + constants::g_screen_width_in_tiles;
		REX_ASSERT_X(dstOffsetInVram >= vram::vBGMap0 && end <= vram::g_vram_end, "A bg map transfer to offset {:#06x} goes outside of the tile maps", dstOffsetInVram);
		m_bg_map_transfer_dest = dstOffsetInVram;
	}

	// ---------------------------------
	// Memory access
	// ---------------------------------
	u8* Hardware::screen_tile_id(s32 x, s32 y)
	{
		REX_ASSERT_X(x >= 0 && x < constants::g_screen_width_in_tiles && y >= 0 && y < constants::g_screen_height_in_tiles, "Coordinate ({}, {}) is outside of the screen", x, y);
		return m_tilemap.data() + y * constants::g_screen_width_in_tiles + x;
	}

	const rex::gfx::OamEntry& Hardware::oam_entry(s32 entryIdx) const
	{
		REX_ASSERT_X(entryIdx >= 0 && entryIdx < rex::gfx::lcd::g_num_oam_entries, "Entry {} doesn't exist in OAM", entryIdx);
		return m_oam_data[entryIdx];
	}
	void Hardware::write_oam_entry(s32 entryIdx, const rex::gfx::OamEntry& entry)
	{
		REX_ASSERT_X(entryIdx >= 0 && entryIdx < rex::gfx::lcd::g_num_oam_entries, "Entry {} doesn't exist in OAM", entryIdx);
		m_oam_data[entryIdx] = entry;
	}
	void Hardware::write_oam_entry_y(s32 entryIdx, u8 y)
	{
		rex::gfx::OamEntry entry = oam_entry(entryIdx);
		entry.y = y;
		write_oam_entry(entryIdx, entry);
	}
	void Hardware::write_oam_entry_position(s32 entryIdx, u8 x, u8 y)
	{
		rex::gfx::OamEntry entry = oam_entry(entryIdx);
		entry.x = x;
		entry.y = y;
		write_oam_entry(entryIdx, entry);
	}
	void Hardware::move_oam_entry(s32 entryIdx, s32 dx, s32 dy)
	{
		rex::gfx::OamEntry entry = oam_entry(entryIdx);
		entry.x = static_cast<u8>(entry.x + dx);
		entry.y = static_cast<u8>(entry.y + dy);
		write_oam_entry(entryIdx, entry);
	}
	void Hardware::copy_oam_entries(s32 dstEntryIdx, s32 srcEntryIdx, s32 count)
	{
		const s32 num_entries = rex::gfx::lcd::g_num_oam_entries;
		REX_ASSERT_X(count >= 0 && dstEntryIdx >= 0 && srcEntryIdx >= 0 && dstEntryIdx + count <= num_entries && srcEntryIdx + count <= num_entries,
			"Copying {} OAM entries from entry {} to entry {} goes outside of OAM", count, srcEntryIdx, dstEntryIdx);

		// Copy in the direction that doesn't overwrite source entries before they're copied
		if (dstEntryIdx < srcEntryIdx)
		{
			for (s32 i = 0; i < count; ++i)
			{
				m_oam_data[dstEntryIdx + i] = m_oam_data[srcEntryIdx + i];
			}
		}
		else
		{
			for (s32 i = count - 1; i >= 0; --i)
			{
				m_oam_data[dstEntryIdx + i] = m_oam_data[srcEntryIdx + i];
			}
		}
	}

	void Hardware::copy_tile_data(u16 dstOffsetInVram, const u8* src, s32 numBytes)
	{
		REX_ASSERT_X(dstOffsetInVram + numBytes <= vram::g_tile_data_end, "Copying outside of tile data, {} bytes to offset {:#06x}", numBytes, dstOffsetInVram);
		m_lcd.write_tile_data(dstOffsetInVram, src, numBytes);
	}
	void Hardware::fill_tile_data(u16 dstOffsetInVram, u8 value, s32 numBytes)
	{
		REX_ASSERT_X(dstOffsetInVram + numBytes <= vram::g_tile_data_end, "Filling outside of tile data, {} bytes at offset {:#06x}", numBytes, dstOffsetInVram);
		m_lcd.fill_tile_data(dstOffsetInVram, value, numBytes);
	}

	void Hardware::copy_tile_ids(u16 dstOffsetInVram, const u8* tileIds, s32 count)
	{
		REX_ASSERT_X(dstOffsetInVram >= vram::vBGMap0 && dstOffsetInVram + count <= vram::g_vram_end, "Copying outside of the tile maps, {} tile ids to offset {:#06x}", count, dstOffsetInVram);
		for_each_tile_map_part(dstOffsetInVram, count, [&](s32 mapIdx, s32 offsetInMap, s32 partCount)
		{
			m_lcd.write_tile_ids(mapIdx, offsetInMap, tileIds, partCount);
			tileIds += partCount;
		});
	}
	void Hardware::fill_tile_ids(u16 dstOffsetInVram, u8 tileId, s32 count)
	{
		REX_ASSERT_X(dstOffsetInVram >= vram::vBGMap0 && dstOffsetInVram + count <= vram::g_vram_end, "Filling outside of the tile maps, {} tile ids at offset {:#06x}", count, dstOffsetInVram);
		for_each_tile_map_part(dstOffsetInVram, count, [&](s32 mapIdx, s32 offsetInMap, s32 partCount)
		{
			m_lcd.fill_tile_ids(mapIdx, offsetInMap, tileId, partCount);
		});
	}

	void Hardware::write_scx_at_line(u8 line, u8 value)
	{
		m_raster_writes.push_back(RasterWrite{ line, value });
		m_registers.rSCX = value;
	}

	// ---------------------------------
	// Super Game Boy
	// ---------------------------------
	void Hardware::enable_sgb()
	{
		m_lcd.set_sgb_enabled(true);
	}

	void Hardware::set_sgb_attribute(s32 x, s32 y, u8 palette)
	{
		REX_ASSERT_X(x >= 0 && x < rex::gfx::sgb::g_attribute_map_width && y >= 0 && y < rex::gfx::sgb::g_attribute_map_height, "8x8 pixel area ({}, {}) is outside of the attribute map", x, y);
		m_lcd.write_sgb_attribute(y * rex::gfx::sgb::g_attribute_map_width + x, palette);
	}

	// ---------------------------------
	// Frame
	// ---------------------------------
	void Hardware::end_frame()
	{
		// home/vblank.asm, in the same order as the original.
		// The original's AutoBgMapTransfer isn't done here, the game calls transfer_bg_map itself
		copy_scroll_registers();
		copy_oam_data();

		set_line_ranges();
		m_raster_writes.clear();
	}

	rex::gfx::LcdFrame* Hardware::lcd()
	{
		return &m_lcd;
	}

	rex::gfx::LcdRegisters Hardware::lcd_registers() const
	{
		const Registers& r = m_registers;
		return rex::gfx::LcdRegisters{ r.rLCDC, r.rSCY, r.rSCX, r.rWY, r.rWX, r.rBGP, r.rOBP0, r.rOBP1 };
	}

	void Hardware::copy_scroll_registers()
	{
		m_registers.rSCX = m_hscx;
		m_registers.rSCY = m_hscy;
		m_registers.rWY = m_hwy;
	}

	void Hardware::copy_oam_data()
	{
		// Copies all 40 entries, like the original. Only the entries that changed get uploaded to the GPU
		m_lcd.write_oam(0, m_oam_data.data(), static_cast<s32>(m_oam_data.size()));
	}

	void Hardware::set_line_ranges()
	{
		using rex::gfx::LcdLineRange;
		using rex::gfx::LcdRegisters;

		// The frame starts with the registers as they are now, rSCX holding the value just copied from hSCX (m_hscx)
		const LcdRegisters frame_registers = lcd_registers();

		rsl::array<LcdLineRange, rex::gfx::lcd::g_screen_height_px> ranges;
		s32 num_ranges = 0;
		ranges[num_ranges++] = LcdLineRange{ 0, frame_registers };

		// A write to rSCX made in the middle of the frame starts a new range of scanlines, from its scanline onwards
		for (const RasterWrite& write : m_raster_writes)
		{
			LcdLineRange& last = ranges[num_ranges - 1];
			REX_ASSERT_X(write.line < rex::gfx::lcd::g_screen_height_px, "rSCX written at scanline {}, which is below the screen", write.line);
			REX_ASSERT_X(write.line >= last.first_line, "rSCX written at scanline {}, after it was already written at scanline {}", write.line, last.first_line);

			LcdRegisters write_registers = last.registers;
			write_registers.scx = write.scx;

			if (write_registers == last.registers)
			{
				// Writing the value it already has doesn't change how the scanlines are drawn
				continue;
			}
			if (write.line == last.first_line)
			{
				// Written again before the LCD reached the scanline, only the last write counts
				last.registers = write_registers;
				continue;
			}

			ranges[num_ranges++] = LcdLineRange{ write.line, write_registers };
		}

		m_lcd.set_line_ranges(ranges.data(), num_ranges);
	}

	void Hardware::transfer_bg_map()
	{
		// AutoBgMapTransfer in home/vcopy.asm copies a third of the tile map every frame while hAutoBGTransferEnabled is set,
		// because the Game Boy can't copy all of it during a single VBlank. That limit doesn't exist here,
		// so the whole tile map is copied at once, and only when the game asks for it.
		// Only tile ids that differ from what's in video memory get marked as changed, so an unchanged tile map uploads nothing.
		//
		// It's copied row by row because the rows don't line up: a row of the tile map is 20 tiles (the screen's width),
		// a row of a bg map is 32 tiles. Every row of the tile map lands at the start of a bg map row, leaving the other 12 tiles of it untouched
		for (s32 row = 0; row < constants::g_screen_height_in_tiles; ++row)
		{
			const u16 dst_offset_in_vram = static_cast<u16>(m_bg_map_transfer_dest + row * g_bg_map_width);
			copy_tile_ids(dst_offset_in_vram, screen_tile_id(0, row), constants::g_screen_width_in_tiles);
		}
	}

	// ---------------------------------
	// Home routines
	// ---------------------------------
	void Hardware::clear_screen(TransferToLcd transferToLcd)
	{
		m_tilemap.fill(constants::chars::space);

		if (transferToLcd)
		{
			transfer_bg_map();
		}
	}

	void Hardware::clear_sprites()
	{
		m_oam_data.fill(rex::gfx::OamEntry{ 0, 0, 0, 0 });
	}

	void Hardware::hide_sprites()
	{
		// Y 160 is below the screen
		for (rex::gfx::OamEntry& sprite : m_oam_data)
		{
			sprite.y = 160;
		}
	}

	void Hardware::clear_vram()
	{
		fill_tile_data(vram::vChars0, 0, vram::g_tile_data_end - vram::vChars0);
		fill_tile_ids(vram::vBGMap0, 0, vram::g_vram_end - vram::vBGMap0);
	}

	void Hardware::clear_bg_map(u16 dstOffsetInVram)
	{
		REX_ASSERT_X(dstOffsetInVram == vram::vBGMap0 || dstOffsetInVram == vram::vBGMap1, "Offset {:#06x} isn't the start of a tile map", dstOffsetInVram);
		fill_tile_ids(dstOffsetInVram, constants::chars::space, rex::gfx::lcd::g_bg_map_size);
	}

	void Hardware::disable_lcd()
	{
		m_registers.rLCDC.lcd_enable = false;
	}

	void Hardware::enable_lcd()
	{
		m_registers.rLCDC.lcd_enable = true;
	}

	void Hardware::gb_pal_normal()
	{
		using rex::gfx::PaletteRegister;
		m_registers.rBGP = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
		m_registers.rOBP0 = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_light, constants::g_shade_white, constants::g_shade_white);
	}

	void Hardware::gb_pal_white_out()
	{
		using rex::gfx::PaletteRegister;
		m_registers.rBGP = PaletteRegister::from_shades(constants::g_shade_white, constants::g_shade_white, constants::g_shade_white, constants::g_shade_white);
		m_registers.rOBP0 = m_registers.rBGP;
		m_registers.rOBP1 = m_registers.rBGP;
	}

	void Hardware::load_gb_pal()
	{
		// FadePal4, home/fade.asm
		using rex::gfx::PaletteRegister;
		m_registers.rBGP = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
		m_registers.rOBP0 = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_light, constants::g_shade_white, constants::g_shade_white);
		m_registers.rOBP1 = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_white, constants::g_shade_white);
	}

	void Hardware::save_screen_tiles_to_buffer1()
	{
		m_tilemap_backup = m_tilemap;
	}

	void Hardware::save_screen_tiles_to_buffer2()
	{
		m_tilemap_backup2 = m_tilemap;
	}

	void Hardware::load_screen_tiles_from_buffer1()
	{
		m_tilemap = m_tilemap_backup;
	}

	void Hardware::load_screen_tiles_from_buffer2()
	{
		m_tilemap = m_tilemap_backup2;
	}

	void Hardware::draw_string(ScreenTileCoord start, rsl::string_view text)
	{
		// Every character becomes 1 tile id in the screen's tile map, written left to right starting at the start tile.
		//
		// Pokémon text leaves an empty row between lines of text: the 2 lines of a text box are on rows 14 and 16, with row 15 in between.
		// The <NEXT> character in the original game (PlaceNextChar in home/text.asm) moves down 2 rows for that reason,
		// and '\n' does the same here: the next line starts 2 rows down, back at the start tile's column.
		// (The original moves down a single row instead when bit 2 of hUILayoutFlags is set, which isn't needed yet)
		constexpr s32 rows_per_line = 2;

		// The original doesn't check anything, a line that's too long carries on at the left edge of the next row
		// and text below the screen overwrites whatever follows the tile map in memory.
		// So check the whole string before writing any of it: every line has to fit on its row and every row has to be on the screen
		s32 row = start.y;
		s32 line_length = 0;
		bool fits = start.x >= 0 && start.x < constants::g_screen_width_in_tiles && start.y >= 0 && start.y < constants::g_screen_height_in_tiles;
		for (char c : text)
		{
			if (c == '\n')
			{
				row += rows_per_line;
				line_length = 0;
				continue;
			}

			++line_length;
			fits &= start.x + line_length <= constants::g_screen_width_in_tiles && row < constants::g_screen_height_in_tiles;
		}
		REX_ASSERT_X(fits, "String \"{}\" drawn at ({}, {}) doesn't fit on the screen", text, start.x, start.y);

		// Everything fits, write the tile ids
		ScreenTileCoord tile = start;
		for (char c : text)
		{
			if (c == '\n')
			{
				tile.x = start.x;
				tile.y += rows_per_line;
				continue;
			}

			*screen_tile_id(tile.x, tile.y) = char_to_tile(c);
			++tile.x;
		}
	}

	void Hardware::draw_text_box_border(ScreenTileCoord topLeft, s32 height, s32 width)
	{
		// The whole box has to be on the screen, the original doesn't check this and would write past the screen's tile map
		const bool fits = topLeft.x >= 0 && topLeft.y >= 0 && width >= 0 && height >= 0
			&& topLeft.x + width + 2 <= constants::g_screen_width_in_tiles
			&& topLeft.y + height + 2 <= constants::g_screen_height_in_tiles;
		REX_ASSERT_X(fits, "Text box of {}x{} at ({}, {}) doesn't fit on the screen, the border included", width, height, topLeft.x, topLeft.y);

		u8* dst = screen_tile_id(topLeft.x, topLeft.y);

		// Draws this into the screen's tile map, here for a width of 4 and a height of 2:
		//
		//   ┌────┐   <- top row:     a corner, width times a horizontal line, a corner
		//   │    │   <- height rows: a vertical line, width spaces, a vertical line
		//   │    │
		//   └────┘   <- bottom row:  a corner, width times a horizontal line, a corner
		//
		// So the box takes up (width + 2) x (height + 2) tiles, the inside being width x height tiles of spaces.
		// Every character is a tile id of the font, see constants::chars.
		//
		// dst points at the top left corner of the box in the screen's tile map, which is 20 tile ids per row, stored row by row.
		// Moving 1 tile id further in memory is moving 1 tile to the right, moving g_screen_width_in_tiles further is moving 1 row down.
		// The inside of the box is cleared to spaces, so this erases whatever was behind the box

		// Write a single row of the box: the left character, width times the middle character, then the right character
		auto place_row = [&](u8* row, u8 left, u8 middle, u8 right)
			{
				row[0] = left;
				for (s32 i = 1; i <= width; ++i)
				{
					row[i] = middle;
				}
				row[width + 1] = right;
			};

		// Row 0, the top border
		place_row(dst, constants::chars::box_top_left, constants::chars::box_horizontal, constants::chars::box_top_right);

		// Rows 1 to height, the inside of the box
		for (s32 row = 1; row <= height; ++row)
		{
			place_row(dst + row * constants::g_screen_width_in_tiles, constants::chars::box_vertical, constants::chars::space, constants::chars::box_vertical);
		}

		// Row height + 1, the bottom border
		place_row(dst + (height + 1) * constants::g_screen_width_in_tiles, constants::chars::box_bottom_left, constants::chars::box_horizontal, constants::chars::box_bottom_right);
	}
}

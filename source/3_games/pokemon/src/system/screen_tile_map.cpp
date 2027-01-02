#include "pokemon/system/screen_tile_map.h"

#include "rex_engine/diagnostics/assert.h"

#include "rex_std/algorithm.h"

namespace pokemon
{
	namespace
	{
		// Convert a character to its tile id, see constants/charmap.asm
		rex::TileID char_to_tile(char c)
		{
			if (c >= 'A' && c <= 'Z') return static_cast<rex::TileID>(0x80 + (c - 'A'));
			if (c >= 'a' && c <= 'z') return static_cast<rex::TileID>(0xA0 + (c - 'a'));
			if (c == ' ') return constants::chars::space;

			REX_ASSERT("Character '{}' is not in the charmap", c);
			return constants::chars::space;
		}
	}

	ScreenTileMap::ScreenTileMap(rex::gfx::Lcd& lcd)
		: m_lcd(lcd)
		, m_bg_map_transfer_dest(vram::vBGMap0)
		, m_tilemap()
		, m_tilemap_backup()
		, m_tilemap_backup2()
	{
		m_tilemap.fill(0);
		m_tilemap_backup.fill(0);
		m_tilemap_backup2.fill(0);
	}

	void ScreenTileMap::set_bg_map_transfer_dest(u16 dstOffsetInVram)
	{
		// transfer_bg_map writes 18 rows of 20 tile ids, every row starting a bg map row (32 tile ids) further.
		// The end of the last row has to stay within the tile maps, it's allowed to run from vBGMap0 into vBGMap1
		const s32 end = dstOffsetInVram + (constants::g_screen_height_in_tiles - 1) * g_bg_map_width + constants::g_screen_width_in_tiles;
		REX_ASSERT_X(dstOffsetInVram >= vram::vBGMap0 && end <= vram::g_vram_end, "A bg map transfer to offset {:#06x} goes outside of the tile maps", dstOffsetInVram);
		m_bg_map_transfer_dest = dstOffsetInVram;
	}

	rex::TileID* ScreenTileMap::screen_tile_id(s32 x, s32 y)
	{
		REX_ASSERT_X(x >= 0 && x < constants::g_screen_width_in_tiles && y >= 0 && y < constants::g_screen_height_in_tiles, "Coordinate ({}, {}) is outside of the screen", x, y);
		return m_tilemap.data() + y * constants::g_screen_width_in_tiles + x;
	}

	void ScreenTileMap::transfer_bg_map()
	{
		// AutoBgMapTransfer in home/vcopy.asm copies a third of the tile map every frame while hAutoBGTransferEnabled is set,
		// because the Game Boy can't copy all of it during a single VBlank. That limit doesn't exist here,
		// so the whole tile map is copied at once, and only when the game asks for it.
		//
		// It's copied row by row because the rows don't line up: a row of the tile map is 20 tiles (the screen's width),
		// a row of a bg map is 32 tiles. Every row of the tile map lands at the start of a bg map row, leaving the other 12 tiles of it untouched
		for (s32 row = 0; row < constants::g_screen_height_in_tiles; ++row)
		{
			const s32 dst_offset_in_vram = m_bg_map_transfer_dest + row * g_bg_map_width;
			m_lcd.write_tile_ids(dst_offset_in_vram, screen_tile_id(0, row), constants::g_screen_width_in_tiles);
		}
	}

	void ScreenTileMap::clear_screen(TransferToLcd transferToLcd)
	{
		m_tilemap.fill(constants::chars::space);

		if (transferToLcd)
		{
			transfer_bg_map();
		}
	}

	void ScreenTileMap::save_tilemap_to_backup1()
	{
		m_tilemap_backup = m_tilemap;
	}

	void ScreenTileMap::save_tilemap_to_backup2()
	{
		m_tilemap_backup2 = m_tilemap;
	}

	void ScreenTileMap::load_tilemap_to_backup1()
	{
		m_tilemap = m_tilemap_backup;
	}

	void ScreenTileMap::load_tilemap_to_backup2()
	{
		m_tilemap = m_tilemap_backup2;
	}

	void ScreenTileMap::draw_string(ScreenTileCoord start, rsl::string_view text)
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

	void ScreenTileMap::draw_text_box_border(ScreenTileCoord topLeft, s32 height, s32 width)
	{
		// The whole box has to be on the screen, the original doesn't check this and would write past the screen's tile map
		const bool fits = topLeft.x >= 0 && topLeft.y >= 0 && width >= 0 && height >= 0
			&& topLeft.x + width + 2 <= constants::g_screen_width_in_tiles
			&& topLeft.y + height + 2 <= constants::g_screen_height_in_tiles;
		REX_ASSERT_X(fits, "Text box of {}x{} at ({}, {}) doesn't fit on the screen, the border included", width, height, topLeft.x, topLeft.y);

		rex::TileID* dst = screen_tile_id(topLeft.x, topLeft.y);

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
		auto place_row = [&](rex::TileID* row, rex::TileID left, rex::TileID middle, rex::TileID right)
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

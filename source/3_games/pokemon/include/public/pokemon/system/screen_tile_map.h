#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/rendering/lcd.h"

#include "pokemon/constants/render_constants.h"
#include "pokemon/system/vram.h"

#include "rex_std/array.h"
#include "rex_std/string_view.h"
#include "rex_std/bonus/math/point.h"
#include "rex_std/bonus/utility/yes_no.h"

namespace pokemon
{
	// A tile of the screen: x is the column (0-19), y is the row (0-17), (0, 0) is the tile at the top left.
	// These count tiles of 8x8 pixels, not pixels
	using ScreenTileCoord = rsl::pointi32;

	// Whether a change to the tile map gets copied into video memory right away (see ScreenTileMap::transfer_bg_map), so it shows up on the LCD
	DEFINE_YES_NO_ENUM(TransferToLcd);

	// The screen's tile map, which the original game builds most of its screens in: 20x18 tile ids, 1 for every tile of the screen.
	// The functions in here change the tile map only, nothing shows up on the LCD until transfer_bg_map copies it into video memory.
	//
	// Not everything goes through here. Tile data, sprites, scrolling and the window are changed directly on the Lcd
	class ScreenTileMap
	{
	public:
		// The LCD is the one transfer_bg_map copies the tile map to, it has to outlive this
		explicit ScreenTileMap(rex::gfx::Lcd& lcd);

		// The tile id at a tile coordinate of the screen in the screen's tile map, (0, 0) is the top left, 20x18 tiles in total.
		// The screen's tile map holds tile ids, not tile data, transfer_bg_map copies it into a bg map in video memory.
		// The tile ids are stored row by row, so the tile ids after the returned one continue along the row and wrap onto the next row.
		// This is hlcoord/decoord/bccoord in the assembly code (macros/coords.asm), "coord" being a tile coordinate of the screen.
		rex::TileID* screen_tile_id(s32 x, s32 y);
		// AutoBgMapTransfer in the original game: copy the whole tile map the game builds the screen in (see screen_tile_id)
		// into the bg map in video memory set with set_bg_map_transfer_dest. Video memory gets uploaded to the GPU at the end of the frame,
		// so this is what makes changes to the tile map show up.
		// Call it after changing the tile map, wherever the original game sets hAutoBGTransferEnabled or relies on it being set.
		// The original copies a third of the tile map per frame and waits 3 frames for all of it to arrive (Delay3).
		// Here it's copied at once, so there's nothing to wait for and the game states leave out every Delay3
		void transfer_bg_map();
		// Set the bg map transfer_bg_map copies the tile map into, hAutoBGTransferDest in the original game.
		// dstOffsetInVram is an offset into video memory, vBGMap0 or vBGMap1 possibly plus an offset into the map.
		// The whole 20x18 tile map has to fit inside the tile maps from there, this asserts if it doesn't
		void set_bg_map_transfer_dest(u16 dstOffsetInVram);

		// ClearScreen: fills the tile map with spaces. The original waits 3 frames afterwards, which isn't needed here.
		// By default the cleared tile map is transferred into video memory, so the screen shows up cleared.
		// Pass TransferToLcd::no where the original clears with hAutoBGTransferEnabled turned off,
		// to keep the old screen on the LCD while the next one is built
		void clear_screen(TransferToLcd transferToLcd = TransferToLcd::yes);
		// SaveScreenTilesToBuffer1/2 and LoadScreenTilesFromBuffer1/2: save the screen's tile map into one of its backups, or restore it.
		// The original's loading also sets hAutoBGTransferEnabled, here call transfer_bg_map to show the restored screen
		void save_tilemap_to_backup1();
		void save_tilemap_to_backup2();
		void load_tilemap_to_backup1();
		void load_tilemap_to_backup2();
		// PlaceString in the original game: draw a string into the screen's tile map, starting at a tile of the screen.
		// '\n' starts a new line 2 rows below the start of the current line, like the <NEXT> character.
		// Every line has to fit on its row and every row has to be on the screen. If they don't, this asserts and writes nothing
		void draw_string(ScreenTileCoord start, rsl::string_view text);
		// TextBoxBorder in the original game: draw a box with a border into the screen's tile map, with its top left corner at a tile of the screen.
		// width and height are the inside of the box in tiles, the border adds 1 tile on every side, so the box takes up (width + 2) x (height + 2) tiles.
		// The whole box has to be on the screen. If it isn't, this asserts and writes nothing
		void draw_text_box_border(ScreenTileCoord topLeft, s32 height, s32 width);

	private:
		rex::gfx::Lcd& m_lcd;

		// The bg map transfer_bg_map copies the tile map into, hAutoBGTransferDest in the original game. See set_bg_map_transfer_dest
		u16 m_bg_map_transfer_dest;

		// The screen's tile map, wTileMap in the original game (ram/wram.asm). 20x18 tile ids, row by row, see screen_tile_id.
		// The game builds the screen in here, instead of writing the tile maps in video memory directly,
		// because video memory can only be written while the LCD isn't drawing. transfer_bg_map copies it into video memory
		rsl::array<rex::TileID, constants::g_screen_area_in_tiles> m_tilemap;

		// Copies of the screen's tile map the game can save the screen into and restore it from later,
		// wTileMapBackup and wTileMapBackup2 in the original game (ram/wram.asm).
		// So yes, the screen's tile map can be stored three times, 360 bytes each. The game uses this to put something
		// on top of the screen and put the screen back afterwards, eg. a text box or menu over the overworld or a battle.
		// The title screen builds two different screens (with and without the version text) and switches between them.
		// There are two backups so a screen saved in one isn't lost when something in between saves into the other
		rsl::array<rex::TileID, constants::g_screen_area_in_tiles> m_tilemap_backup;
		rsl::array<rex::TileID, constants::g_screen_area_in_tiles> m_tilemap_backup2;
	};
}

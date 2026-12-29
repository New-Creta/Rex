#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/rendering/lcd_frame.h"

#include "pokemon/constants/render_constants.h"

#include "rex_std/array.h"
#include "rex_std/string_view.h"
#include "rex_std/bonus/math/point.h"
#include "rex_std/bonus/utility/yes_no.h"

namespace pokemon
{
	// A tile of the screen: x is the column (0-19), y is the row (0-17), (0, 0) is the tile at the top left.
	// These count tiles of 8x8 pixels, not pixels
	using ScreenTileCoord = rsl::pointi32;

	// Whether a change to the tile map gets copied into video memory right away (see Hardware::transfer_bg_map), so it shows up on the LCD
	DEFINE_YES_NO_ENUM(TransferToLcd);

	// The size in bytes of a number of tiles, every tile being 16 bytes.
	// The "tiles" macro in the original game (macros/gfx.asm), eg. "ds $80 tiles" reserves the bytes of $80 tiles
	constexpr u16 tiles_to_bytes(s32 numTiles)
	{
		return static_cast<u16>(numTiles * rex::gfx::lcd::g_num_bytes_per_tile);
	}

	// Video memory, see ram/vram.asm
	// On the Game Boy, video memory is the 8 KB at $8000-$9FFF. Here it's addressed with offsets from the start of video memory,
	// so the same layout maps onto 0x0000-0x1FFF:
	//
	//   Game Boy      Offset          Name      Contents
	//   $8000-$87FF   0x0000-0x07FF   vChars0   tile data, tiles 0-127
	//   $8800-$8FFF   0x0800-0x0FFF   vChars1   tile data, tiles 128-255
	//   $9000-$97FF   0x1000-0x17FF   vChars2   tile data, tiles 256-383
	//   $9800-$9BFF   0x1800-0x1BFF   vBGMap0   tile map 0, 32x32 tile ids
	//   $9C00-$9FFF   0x1C00-0x1FFF   vBGMap1   tile map 1, 32x32 tile ids
	//
	// The names are the ones the original game uses, their values are the offsets instead of the Game Boy addresses.
	// An address from the original game becomes an offset by subtracting $8000
	namespace vram
	{
		constexpr u16 vChars0 = 0x0000;
		constexpr u16 vChars1 = 0x0800;
		constexpr u16 vChars2 = 0x1000;
		constexpr u16 vBGMap0 = 0x1800;
		constexpr u16 vBGMap1 = 0x1C00;

		// One past the last byte of tile data, the tile maps follow it
		constexpr u16 g_tile_data_end = vBGMap0;
		// One past the last byte of video memory
		constexpr u16 g_vram_end = 0x2000;

		// A Pokémon's front or back picture is at most 7x7 tiles
		constexpr s32 g_max_pic_width_in_tiles = 7;
		constexpr s32 g_max_pic_size_in_tiles = g_max_pic_width_in_tiles * g_max_pic_width_in_tiles;

		// The original game gives the same video memory different names depending on what it's showing.
		// battle/menu
		constexpr u16 vSprites = vChars0;
		constexpr u16 vFont = vChars1;
		constexpr u16 vFrontPic = vChars2;
		constexpr u16 vBackPic = vFrontPic + tiles_to_bytes(g_max_pic_size_in_tiles);

		// title
		// The Pokémon logo is split in two: its first $60 tiles go into vTitleLogo (vChars1) and its last $10 tiles into vTitleLogo2 (vChars2).
		// The start of vChars2 holds the Pokémon shown on the title screen, which is loaded into vFrontPic,
		// so vTitleLogo2 starts right after the room vFrontPic needs for the biggest picture, 7x7 tiles.
		// In ram/vram.asm this is the "ds 7 * 7 tiles" in front of vTitleLogo2
		constexpr u16 vTitleLogo = vChars1;
		constexpr u16 vTitleLogo2 = vFrontPic + tiles_to_bytes(g_max_pic_size_in_tiles);
	}

	constexpr s32 g_bg_map_width = rex::gfx::lcd::g_bg_map_width;

	// The value the original game sets rLCDC to when it boots (rLCDC_DEFAULT in home/init.asm)
	constexpr rex::gfx::LcdControl default_lcd_control()
	{
		rex::gfx::LcdControl lcdc{};
		lcdc.bg_window_enable = true;       // the background and window are drawn
		lcdc.sprites_enable = true;         // sprites are drawn
		lcdc.tall_sprites = false;          // sprites are 8x8
		lcdc.bg_tile_map_1 = false;         // the background uses vBGMap0
		lcdc.bg_window_use_vchars0 = false; // background and window tile ids refer to vChars2 and vChars1
		lcdc.window_enable = true;          // the window is drawn
		lcdc.window_tile_map_1 = true;      // the window uses vBGMap1
		lcdc.lcd_enable = true;             // the LCD is on
		return lcdc;
	}
	constexpr rex::gfx::LcdControl g_lcdc_default = default_lcd_control();

	// The Game Boy hardware the original game talks to, plus the RAM the original game's vblank handler uses.
	//
	// Video memory, OAM and the registers live directly in the LcdFrame that gets drawn, so there's only a single copy of them.
	// Nothing outside of Hardware writes to the LcdFrame. Every write goes through Hardware, which forwards it to the LcdFrame:
	// - tile data as a start and a size
	// - tile ids into 1 of the 2 tile maps
	// - OAM during OAM DMA
	// The renderer uploads all of it to the GPU every frame, so it doesn't matter how much of it the game writes.
	//
	// A frame goes as follows:
	// 1) begin_frame(): drops the mid frame changes of rSCX made during the previous frame
	// 2) game code:     writes registers, video memory, the CPU's copy of OAM, the screen's tile map and hSCX/hSCY/hWY, exactly like the original game
	// 3) end_frame():   the same work the original VBlank handler does (copy scroll registers, OAM DMA)
	// 4) the renderer draws the LcdFrame
	//
	// In the original game, VBlank runs right after the game code of a frame finishes (DelayFrame waits for it),
	// and the LCD then draws what VBlank copied while the game code of the next frame runs.
	// Running the VBlank work in end_frame does the same, the frame that gets drawn holds everything the game code wrote that frame
	class Hardware
	{
	public:
		Hardware();

		// ---------------------------------
		// Hardware registers
		// ---------------------------------
		// The LCD's registers, the ones the frame gets drawn with. LcdRegisters mentions the name the original game uses for each of them, eg. scx is rSCX
		rex::gfx::LcdRegisters registers() const;
		// Replace the LCD's registers. To change some of them: copy the current ones with registers(), change the copy and set it back.
		// Other functions change registers as well (eg. gb_pal_normal), so don't call those in between or their changes get overwritten
		void set_registers(rex::gfx::LcdRegisters registers);

		// ---------------------------------
		// HRAM used by the VBlank handler
		// ---------------------------------
		// The background scroll and window position for the next frame. The game sets these instead of rSCX, rSCY and rWY,
		// end_frame() copies them into the registers, so the registers only change between frames and never while the LCD is drawing.
		//
		// Set the background scroll X, hSCX in the original game
		void set_bg_scroll_x(u8 scx);
		// Set the background scroll Y, hSCY in the original game
		void set_bg_scroll_y(u8 scy);
		// Scroll the background by a number of pixels, wrapping around like the byte hSCX is in the original game
		void scroll_bg_x(s32 dx);
		// Scroll the background by a number of pixels, wrapping around like the byte hSCY is in the original game
		void scroll_bg_y(s32 dy);
		// Set the screen line the top of the window is at, hWY in the original game.
		// The window covers the screen from that line down to the bottom, see hide_window to not show it at all
		void set_window_y(u8 wy);
		// Move the window below the screen so none of it is drawn.
		// The window covers the screen from line hWY down to the bottom. The screen's lines are 0-143,
		// so with hWY at 144 (0x90 in the original game) the window starts below the last line and covers nothing.
		// This is how the original game hides the window, instead of turning it off in rLCDC
		void hide_window();

		// Set the bg map transfer_bg_map copies the tile map into, hAutoBGTransferDest in the original game.
		// dstOffsetInVram is an offset into video memory, vBGMap0 or vBGMap1 possibly plus an offset into the map.
		// The whole 20x18 tile map has to fit inside the tile maps from there, this asserts if it doesn't
		void set_bg_map_transfer_dest(u16 dstOffsetInVram);

		// ---------------------------------
		// Memory access
		// ---------------------------------
		// The tile id at a tile coordinate of the screen in the screen's tile map, (0, 0) is the top left, 20x18 tiles in total.
		// The screen's tile map holds tile ids, not tile data, transfer_bg_map copies it into a bg map in video memory.
		// The tile ids are stored row by row, so the tile ids after the returned one continue along the row and wrap onto the next row.
		// This is hlcoord/decoord/bccoord in the assembly code (macros/coords.asm), "coord" being a tile coordinate of the screen.
		u8* screen_tile_id(s32 x, s32 y);
		// The CPU's copy of OAM, the sprites the game sets up for the next frame.
		// In the original game this is wShadowOAM (wShadowOAMSpriteXX for a single entry).
		// The game can't write to OAM directly while the LCD is drawing, so it edits this copy instead,
		// end_frame() copies it into OAM like the original game's OAM DMA does.
		// The copy can only be changed through the functions below, every entry index has to be 0-39.
		//
		// An entry of the CPU's copy of OAM
		const rex::gfx::OamEntry& oam_entry(s32 entryIdx) const;
		// Overwrite an entry
		void write_oam_entry(s32 entryIdx, const rex::gfx::OamEntry& entry);
		// Change the Y of an entry, keeping the rest. Y 160 or more puts the sprite below the screen
		void write_oam_entry_y(s32 entryIdx, u8 y);
		// Change the X and Y of an entry, keeping its tile and attributes
		void write_oam_entry_position(s32 entryIdx, u8 x, u8 y);
		// Move an entry by a number of pixels. X and Y wrap around like the bytes they are in the original game
		void move_oam_entry(s32 entryIdx, s32 dx, s32 dy);
		// Copy a number of entries to another index, the source and destination are allowed to overlap
		void copy_oam_entries(s32 dstEntryIdx, s32 srcEntryIdx, s32 count);

		// Copy tile data into video memory. dstOffsetInVram is in bytes from the start of video memory and has to be within the tile data,
		// 0x0000-0x17FF (vChars0, vChars1 and vChars2), see the vram namespace
		void copy_tile_data(u16 dstOffsetInVram, const u8* src, s32 numBytes);
		// Set tile data in video memory to a single value, dstOffsetInVram has to be within 0x0000-0x17FF. FillMemory in the original game
		void fill_tile_data(u16 dstOffsetInVram, u8 value, s32 numBytes);
		// Copy tile ids into the tile maps in video memory. dstOffsetInVram is in bytes from the start of video memory and has to be within the tile maps,
		// 0x1800-0x1FFF (vBGMap0 and vBGMap1), see the vram namespace. Can run from vBGMap0 into vBGMap1
		void copy_tile_ids(u16 dstOffsetInVram, const u8* tileIds, s32 count);
		// Set tile ids in the tile maps to a single tile id, dstOffsetInVram has to be within 0x1800-0x1FFF. FillMemory in the original game
		void fill_tile_ids(u16 dstOffsetInVram, u8 tileId, s32 count);

		// AutoBgMapTransfer in the original game: copy the whole tile map the game builds the screen in (see screen_tile_id)
		// into the bg map in video memory set with set_bg_map_transfer_dest. Video memory gets uploaded to the GPU at the end of the frame,
		// so this is what makes changes to the tile map show up.
		// Call it after changing the tile map, wherever the original game sets hAutoBGTransferEnabled or relies on it being set.
		// The original copies a third of the tile map per frame and waits 3 frames for all of it to arrive (Delay3).
		// Here it's copied at once, the Delay3 after it is kept so the timing matches the original
		void transfer_bg_map();

		// Change rSCX starting at a scanline, the same as waiting for rLY and then writing rSCX.
		// The value is used up to the next scanline with a change, or the bottom of the screen. Only affects the current frame.
		// The changes can be made in any order, changing the same scanline again replaces its previous value
		void write_scx_at_line(u8 line, u8 value);

		// ---------------------------------
		// Super Game Boy
		// ---------------------------------
		// Colour the frame with a Super Game Boy from now on
		void enable_sgb();
		// Set the palette of an 8x8 pixel area of the screen in the Super Game Boy's attribute map.
		// x and y are not screen pixels, they count 8x8 pixel areas: x is 0-19 and y is 0-17, (0, 0) is the area at the top left of the screen.
		// The area at (x, y) covers screen pixels (x * 8, y * 8) up to and including (x * 8 + 7, y * 8 + 7)
		void set_sgb_attribute(s32 x, s32 y, u8 palette);

		// ---------------------------------
		// Frame
		// ---------------------------------
		// Call before running the game code of a frame. Drops the changes write_scx_at_line made to the previous frame
		void begin_frame();
		// Call once the game code of a frame is done. Does the work of the original game's VBlank handler (home/vblank.asm):
		// - copies the next frame's scroll and window position (hSCX, hSCY and hWY) into rSCX, rSCY and rWY
		// - copies the CPU's copy of OAM into OAM (OAM DMA)
		void end_frame();
		// The frame to hand to the renderer. Write to it through Hardware only
		rex::gfx::LcdFrame* lcd();

		// ---------------------------------
		// Home routines
		// ---------------------------------
		// ClearScreen fills the tile map with spaces and then waits 3 frames, the caller is responsible for the wait.
		// By default the cleared tile map is transferred into video memory, so the screen shows up cleared.
		// Pass TransferToLcd::no where the original clears with hAutoBGTransferEnabled turned off,
		// to keep the old screen on the LCD while the next one is built
		void clear_screen(TransferToLcd transferToLcd = TransferToLcd::yes);
		void clear_sprites();
		void hide_sprites();
		void clear_vram();
		// ClearBgMap: fill a tile map with spaces, dstOffsetInVram is vBGMap0 or vBGMap1
		void clear_bg_map(u16 dstOffsetInVram);
		void disable_lcd();
		void enable_lcd();
		void gb_pal_normal();
		void gb_pal_white_out();
		void load_gb_pal();
		// SaveScreenTilesToBuffer1/2 and LoadScreenTilesFromBuffer1/2: save the screen's tile map into one of its backups, or restore it.
		// The original's loading also sets hAutoBGTransferEnabled, here call transfer_bg_map to show the restored screen
		void save_screen_tiles_to_buffer1();
		void save_screen_tiles_to_buffer2();
		void load_screen_tiles_from_buffer1();
		void load_screen_tiles_from_buffer2();
		// PlaceString in the original game: draw a string into the screen's tile map, starting at a tile of the screen.
		// '\n' starts a new line 2 rows below the start of the current line, like the <NEXT> character.
		// Every line has to fit on its row and every row has to be on the screen. If they don't, this asserts and writes nothing
		void draw_string(ScreenTileCoord start, rsl::string_view text);
		// TextBoxBorder in the original game: draw a box with a border into the screen's tile map, with its top left corner at a tile of the screen.
		// width and height are the inside of the box in tiles, the border adds 1 tile on every side, so the box takes up (width + 2) x (height + 2) tiles.
		// The whole box has to be on the screen. If it isn't, this asserts and writes nothing
		void draw_text_box_border(ScreenTileCoord topLeft, s32 height, s32 width);

	private:
		// The scroll and window position are the values the game wants for the next frame, VBlank copies them into the registers
		void copy_scroll_registers();
		// hDMARoutine: copy the CPU's copy of OAM into OAM
		void copy_oam_data();

	private:
		// The scroll and window position for the next frame, hSCX, hSCY and hWY in the original game (ram/hram.asm). See set_bg_scroll_x
		u8 m_hscx;
		u8 m_hscy;
		u8 m_hwy;
		// The bg map transfer_bg_map copies the tile map into, hAutoBGTransferDest in the original game. See set_bg_map_transfer_dest
		u16 m_bg_map_transfer_dest;

		// The CPU's copy of OAM, wShadowOAM in the original game (ram/wram.asm). See oam_entry
		rex::gfx::Oam m_oam_data;

		// The screen's tile map, wTileMap in the original game (ram/wram.asm). 20x18 tile ids, row by row, see screen_tile_id.
		// The game builds the screen in here, instead of writing the tile maps in video memory directly,
		// because video memory can only be written while the LCD isn't drawing. transfer_bg_map copies it into video memory
		rsl::array<u8, constants::g_screen_area_in_tiles> m_tilemap;

		// Copies of the screen's tile map the game can save the screen into and restore it from later,
		// wTileMapBackup and wTileMapBackup2 in the original game (ram/wram.asm).
		// So yes, the screen's tile map can be stored three times, 360 bytes each. The game uses this to put something
		// on top of the screen and put the screen back afterwards, eg. a text box or menu over the overworld or a battle.
		// The title screen builds two different screens (with and without the version text) and switches between them.
		// There are two backups so a screen saved in one isn't lost when something in between saves into the other
		rsl::array<u8, constants::g_screen_area_in_tiles> m_tilemap_backup;
		rsl::array<u8, constants::g_screen_area_in_tiles> m_tilemap_backup2;

		rex::gfx::LcdFrame m_lcd;
	};
}

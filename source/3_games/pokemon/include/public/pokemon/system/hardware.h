#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/rendering/lcd_frame.h"

#include "pokemon/constants/render_constants.h"

#include "rex_std/array.h"
#include "rex_std/string_view.h"
#include "rex_std/vector.h"

namespace pokemon
{
	// Video memory addresses, see ram/vram.asm
	namespace vram
	{
		constexpr u16 vChars0 = 0x8000;
		constexpr u16 vChars1 = 0x8800;
		constexpr u16 vChars2 = 0x9000;
		constexpr u16 vBGMap0 = 0x9800;
		constexpr u16 vBGMap1 = 0x9C00;

		// battle/menu
		constexpr u16 vSprites = 0x8000;
		constexpr u16 vFont = 0x8800;
		constexpr u16 vFrontPic = 0x9000;

		// title
		constexpr u16 vTitleLogo = 0x8800;
		constexpr u16 vTitleLogo2 = 0x9000 + 7 * 7 * 16;
	}

	// "tile" macro: the byte offset of a tile in video memory
	constexpr u16 tiles(s32 numTiles)
	{
		return static_cast<u16>(numTiles * rex::gfx::lcd::g_num_bytes_per_tile);
	}

	constexpr s32 g_screen_area_in_tiles = constants::g_screen_width_in_tiles * constants::g_screen_height_in_tiles;
	constexpr s32 g_bg_map_width = rex::gfx::lcd::g_bg_map_width;

	// home/init.asm
	constexpr u8 g_lcdc_default = 0b11100011;

	// Shades, see constants/gfx_constants.asm
	constexpr u8 SHADE_WHITE = 0;
	constexpr u8 SHADE_LIGHT = 1;
	constexpr u8 SHADE_DARK = 2;
	constexpr u8 SHADE_BLACK = 3;

	// ldpal macro: build a palette register value, colour 3 first
	constexpr u8 ldpal(u8 color3, u8 color2, u8 color1, u8 color0)
	{
		return static_cast<u8>(color3 << 6 | color2 << 4 | color1 << 2 | color0);
	}

	// Characters, see constants/charmap.asm
	namespace chars
	{
		constexpr u8 space = 0x7F;
		constexpr u8 box_top_left = 0x79;
		constexpr u8 box_horizontal = 0x7A;
		constexpr u8 box_top_right = 0x7B;
		constexpr u8 box_vertical = 0x7C;
		constexpr u8 box_bottom_left = 0x7D;
		constexpr u8 box_bottom_right = 0x7E;
		constexpr u8 cursor = 0xED; // ▶
	}

	// The Game Boy hardware the original game talks to, plus the RAM the original game's vblank handler uses.
	// Names match the original game (constants/hardware_constants.asm, ram/hram.asm, ram/wram.asm)
	// so code ported from the original reads the same.
	//
	// Video memory and OAM live directly in the LcdFrame that gets drawn, so there's only a single copy of them.
	// Nothing outside of Hardware can write to the LcdFrame directly. Every write goes through Hardware,
	// which marks the bytes that changed so only those get uploaded to the GPU.
	//
	// A frame goes as follows:
	// 1) vblank():    the same work the original VBlank handler does (copy scroll registers, auto bg map transfer, OAM DMA)
	// 2) game code:   writes registers, video memory, the shadow OAM and the tile map, exactly like the original game
	// 3) end_frame(): records the registers for every scanline, including mid frame changes, so the frame can be drawn
	class Hardware
	{
	public:
		Hardware();

		// ---------------------------------
		// Hardware registers
		// ---------------------------------
		u8 rLCDC;
		u8 rSCY;
		u8 rSCX;
		u8 rWY;
		u8 rWX;
		u8 rBGP;
		u8 rOBP0;
		u8 rOBP1;

		// ---------------------------------
		// HRAM and WRAM used by the VBlank handler
		// ---------------------------------
		u8 hSCX;
		u8 hSCY;
		u8 hWY;
		bool hAutoBGTransferEnabled;
		u16 hAutoBGTransferDest;
		u8 hAutoBGTransferPortion;

		rsl::array<u8, rex::gfx::lcd::g_num_oam_entries * rex::gfx::lcd::g_num_bytes_per_oam_entry> wShadowOAM;
		rsl::array<u8, g_screen_area_in_tiles> wTileMap;
		rsl::array<u8, g_screen_area_in_tiles> wTileMapBackup;
		rsl::array<u8, g_screen_area_in_tiles> wTileMapBackup2;

		// ---------------------------------
		// Memory access
		// ---------------------------------
		// hlcoord: access the tile map at a screen coordinate
		u8* coord(s32 x, s32 y);
		// wShadowOAMSpriteXX: access a sprite in the shadow OAM
		u8* shadow_oam_sprite(s32 spriteIdx);
		// Copy data into video memory ($8000-$9FFF)
		void copy_video_data(u16 dst, const u8* src, s32 numBytes);
		// FillMemory: fill video memory ($8000-$9FFF) with a single value
		void fill_video_data(u16 dst, u8 value, s32 numBytes);

		// Change rSCX starting at a scanline, the same as waiting for rLY and then writing rSCX.
		// Only affects the current frame
		void write_scx_at_line(u8 line, u8 value);

		// ---------------------------------
		// Super Game Boy
		// ---------------------------------
		// Colour the frame with a Super Game Boy from now on
		void enable_sgb();
		// Set the palette of an 8x8 cell of the Super Game Boy's attribute map
		void set_sgb_attribute(s32 x, s32 y, u8 palette);

		// ---------------------------------
		// Frame
		// ---------------------------------
		void vblank();
		void end_frame();
		const rex::gfx::LcdFrame& lcd() const;
		// The parts of the LcdFrame that changed since the renderer last uploaded it
		rex::gfx::LcdFrameChanges& lcd_changes();

		// ---------------------------------
		// Home routines
		// ---------------------------------
		// ClearScreen fills the tile map and then waits 3 frames, the caller is responsible for the wait
		void clear_screen();
		void clear_sprites();
		void hide_sprites();
		void clear_vram();
		void clear_bg_map(u16 address);
		void disable_lcd();
		void enable_lcd();
		void gb_pal_normal();
		void gb_pal_white_out();
		void load_gb_pal();
		void save_screen_tiles_to_buffer1();
		void save_screen_tiles_to_buffer2();
		void load_screen_tiles_from_buffer1();
		void load_screen_tiles_from_buffer2();
		// PlaceString: '\n' moves 2 rows down, like the "next" control character
		void place_string(u8* dst, rsl::string_view text);
		// TextBoxBorder: draw a box of width x height tiles, excluding the border
		void text_box_border(u8* dst, s32 height, s32 width);

	private:
		void auto_bg_map_transfer();

		// Write a byte of video memory at a Game Boy address ($8000-$9FFF)
		void write_vram(u16 address, u8 value);
		// Every write to the LcdFrame goes through here.
		// Writes data to a section of the LcdFrame and marks the bytes whose value changed, the offset is in bytes from the start of the section
		void write_lcd(rex::gfx::LcdFrameSection section, s32 offset, const void* data, s32 size);

	private:
		struct RasterWrite
		{
			u8 line;
			u8 scx;
		};

		rex::gfx::LcdFrame m_lcd;
		rex::gfx::LcdFrameChanges m_lcd_changes;
		rsl::vector<RasterWrite> m_raster_writes;
		u8 m_frame_start_scx;
	};
}

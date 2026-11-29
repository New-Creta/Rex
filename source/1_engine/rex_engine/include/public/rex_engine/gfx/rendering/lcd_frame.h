#pragma once

#include "rex_engine/engine/types.h"

#include "rex_std/array.h"

namespace rex
{
	namespace gfx
	{
		// The Game Boy's LCD draws a frame from video memory (tile data and background maps),
		// object attribute memory (sprites) and a handful of registers.
		// LcdFrame holds all of that, laid out the same way the Game Boy does,
		// so a game can write to it the same way the original game wrote to the hardware.
		// It also holds what a Super Game Boy needs to colour the frame (see the sgb namespace below).
		// The whole frame is ~9.9KB and gets uploaded to the GPU as a single byte buffer.
		// The pixel shader (lcd.hlsl) then draws the frame the same way the LCD would.

		namespace lcd
		{
			constexpr s32 g_screen_width_px = 160;
			constexpr s32 g_screen_height_px = 144;

			constexpr s32 g_tile_size_px = 8;
			constexpr s32 g_num_bytes_per_tile = 16;
			// $8000-$97FF, 3 blocks of 128 tiles (vChars0, vChars1, vChars2)
			constexpr s32 g_num_vram_tiles = 384;
			constexpr s32 g_num_tiles_per_block = 128;

			// A background map is 32x32 tiles, there are 2 of them ($9800 and $9C00)
			constexpr s32 g_bg_map_width = 32;
			constexpr s32 g_bg_map_height = 32;
			constexpr s32 g_bg_map_size = g_bg_map_width * g_bg_map_height;
			constexpr s32 g_num_bg_maps = 2;

			// Object attribute memory, 40 sprites of 4 bytes: Y, X, tile, attributes
			constexpr s32 g_num_oam_entries = 40;
			constexpr s32 g_num_bytes_per_oam_entry = 4;
			// Sprite coordinates in OAM are offset, so a sprite can be partially off screen
			constexpr s32 g_oam_y_offset = 16;
			constexpr s32 g_oam_x_offset = 8;

			// rLCDC bits
			constexpr u8 g_lcdc_bg_enable = 1 << 0;
			constexpr u8 g_lcdc_obj_enable = 1 << 1;
			constexpr u8 g_lcdc_obj_8x16 = 1 << 2;
			constexpr u8 g_lcdc_bg_map_9c00 = 1 << 3;
			constexpr u8 g_lcdc_tile_data_8000 = 1 << 4;
			constexpr u8 g_lcdc_window_enable = 1 << 5;
			constexpr u8 g_lcdc_window_map_9c00 = 1 << 6;
			constexpr u8 g_lcdc_enable = 1 << 7;

			// OAM attribute bits
			constexpr u8 g_oam_obp1 = 1 << 4;
			constexpr u8 g_oam_hflip = 1 << 5;
			constexpr u8 g_oam_vflip = 1 << 6;
			constexpr u8 g_oam_behind_bg = 1 << 7;
		}

		// The Super Game Boy colours the picture the LCD outputs.
		// It splits the screen into a grid of 8x8 pixel cells, the attribute map, and every cell picks 1 of 4 colour palettes.
		// The grid is fixed to the screen, so it doesn't scroll with the background,
		// and it doesn't know whether a pixel came from the background or a sprite, sprites get the palette of the cell they're drawn in.
		namespace sgb
		{
			constexpr s32 g_attribute_map_width = lcd::g_screen_width_px / lcd::g_tile_size_px;   // 20 cells
			constexpr s32 g_attribute_map_height = lcd::g_screen_height_px / lcd::g_tile_size_px; // 18 cells
			constexpr s32 g_attribute_map_size = g_attribute_map_width * g_attribute_map_height;

			// The number of colour palettes a cell can pick from
			constexpr s32 g_num_palettes = 4;
		}

		// The registers that decide how a single scanline is drawn.
		// Games change these in the middle of a frame for effects (eg. scrolling only part of the screen)
		// so they're stored per scanline.
		// Layout must match the line registers in lcd.hlsl
		struct LcdLineRegisters
		{
			u8 lcdc;
			u8 scy;
			u8 scx;
			u8 wy;
			u8 wx;
			u8 bgp;
			u8 obp0;
			u8 obp1;
		};

		// Layout must match the offsets in lcd.hlsl
		struct LcdFrame
		{
			rsl::array<u8, lcd::g_num_vram_tiles * lcd::g_num_bytes_per_tile> tile_data;  // $8000-$97FF
			rsl::array<u8, lcd::g_num_bg_maps * lcd::g_bg_map_size> bg_maps;              // $9800-$9FFF
			rsl::array<u8, lcd::g_num_oam_entries * lcd::g_num_bytes_per_oam_entry> oam;  // $FE00-$FE9F
			rsl::array<LcdLineRegisters, lcd::g_screen_height_px> line_registers;

			// Super Game Boy
			// The palette (0-3) of every 8x8 cell of the screen, row by row starting at the top left. 1 byte per cell
			rsl::array<u8, sgb::g_attribute_map_size> sgb_attributes;
			// Non zero when the frame is coloured by a Super Game Boy, using the attribute map.
			// Stored as 4 bytes as the shader reads 4 bytes at a time
			u32 sgb_enabled;
		};

		static_assert(sizeof(LcdLineRegisters) == 8, "LcdLineRegisters layout must match lcd.hlsl");
		static_assert(sizeof(LcdFrame) == 6144 + 2048 + 160 + 1152 + 360 + 4, "LcdFrame layout must match lcd.hlsl");
	}
}
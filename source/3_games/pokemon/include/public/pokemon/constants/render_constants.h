#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/engine/types_2d.h"

namespace pokemon
{
	namespace constants
	{
		constexpr u8 g_map_padding_blocks = 3;
		
		// The width and height of a single row of the tilemap in vram (represented in tiles)
		constexpr u8 g_vram_tilemap_width = 16;
		constexpr u8 g_vram_tilemap_height = 24;
		
		constexpr u8 g_screen_width = 160;
		constexpr u8 g_screen_height = 144;

		// Tiles
		constexpr u8 g_tile_width_px = 8;
		constexpr u8 g_tile_height_px = 8;
		
		constexpr u8 g_tile_size_px = g_tile_width_px * g_tile_height_px;
		
		constexpr u8 g_screen_width_in_tiles = g_screen_width / g_tile_width_px;
		constexpr u8 g_screen_height_in_tiles = g_screen_height / g_tile_height_px;
		constexpr s32 g_screen_area_in_tiles = g_screen_width_in_tiles * g_screen_height_in_tiles;

		// Shades a palette register can give a colour index, from light to dark. See constants/gfx_constants.asm
		constexpr u8 g_shade_white = 0;
		constexpr u8 g_shade_light = 1;
		constexpr u8 g_shade_dark = 2;
		constexpr u8 g_shade_black = 3;

		// Tile ids of characters in the font, see constants/charmap.asm.
		// The font is loaded into vFont (vChars1), so these are tile ids in the background's tile map
		namespace chars
		{
			constexpr rex::TileID space = 0x7F;
			constexpr rex::TileID box_top_left = 0x79;     // ┌
			constexpr rex::TileID box_horizontal = 0x7A;   // ─
			constexpr rex::TileID box_top_right = 0x7B;    // ┐
			constexpr rex::TileID box_vertical = 0x7C;     // │
			constexpr rex::TileID box_bottom_left = 0x7D;  // └
			constexpr rex::TileID box_bottom_right = 0x7E; // ┘
			constexpr rex::TileID cursor = 0xED;           // ▶
		}

		// Squares
		constexpr u8 g_num_tiles_per_square_row = 2;
		constexpr u8 g_num_tiles_per_square_column = 2;
		constexpr u8 g_num_tiles_per_square = g_num_tiles_per_square_row * g_num_tiles_per_square_column;

		constexpr u8 g_square_width_px = g_num_tiles_per_square_row * g_tile_width_px;
		constexpr u8 g_square_height_px = g_num_tiles_per_square_column * g_tile_height_px;
		
		constexpr u8 g_screen_width_in_squares = g_screen_width / g_square_width_px;
		constexpr u8 g_screen_height_in_squares = g_screen_height / g_square_height_px;
		
		constexpr u16 g_square_size_px = g_square_width_px * g_square_height_px;

		// Blocks
		constexpr u8 g_num_tiles_per_block_row = 4;
		constexpr u8 g_num_tiles_per_block_column = 4;
		constexpr u8 g_num_tiles_per_block = g_num_tiles_per_block_row * g_num_tiles_per_block_column;

		constexpr u8 g_block_width_px = g_num_tiles_per_block_row * g_tile_width_px;
		constexpr u8 g_block_height_px = g_num_tiles_per_block_column * g_tile_height_px;

		constexpr u8 g_screen_width_in_blocks = g_screen_width / g_block_width_px;
		constexpr u8 g_screen_height_in_blocks = g_screen_height / g_block_height_px;
		
		constexpr u16 g_block_size_px = g_block_width_px * g_block_height_px;

		class ScreenObjectSize
		{
		public:
			constexpr explicit ScreenObjectSize(u8 sizeInPixels = 0)
				: m_size_in_pixels(sizeInPixels)
			{
			}

		private:
			u8 m_size_in_pixels;
		};







		constexpr rsl::pointi8 g_camera_look_ahead =
		{
			16,
			8
		};

		constexpr rsl::pointi8 player_render_position_top_left = { 8,8 };
		constexpr rsl::pointi8 player_render_position_bottom_right = 
		{ 
			g_screen_width_in_tiles,
			g_screen_height_in_tiles 
		};
	}
}


constexpr pokemon::constants::ScreenObjectSize operator""_tile_width(unsigned long long val)
{
	return pokemon::constants::ScreenObjectSize(static_cast<s8>(val));
}
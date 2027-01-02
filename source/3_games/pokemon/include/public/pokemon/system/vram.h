#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/rendering/lcd.h"

namespace pokemon
{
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
}

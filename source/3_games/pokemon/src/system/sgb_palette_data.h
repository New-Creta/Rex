#pragma once

#include "rex_engine/engine/defines.h"
#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/rendering/palettes.h"

#include "rex_std/array.h"
#include "rex_std/bonus/math/point.h"

// The Super Game Boy data of the original game. Only used by PaletteManager

namespace pokemon
{
	// The colour palettes the game sends to the Super Game Boy when it boots (SuperPalettes, data/sgb/sgb_palettes.asm)
	// Names and order match the PAL_* constants in constants/palette_constants.asm
	enum class SgbPalette : u8
	{
		Route,
		Pallet,
		Viridian,
		Pewter,
		Cerulean,
		Lavender,
		Vermilion,
		Celadon,
		Fuchsia,
		Cinnabar,
		Indigo,
		Saffron,
		TownMap,
		Logo1,
		Logo2,
		Pal0F,
		MewMon,
		BlueMon,
		RedMon,
		CyanMon,
		PurpleMon,
		BrownMon,
		GreenMon,
		PinkMon,
		YellowMon,
		GreyMon,
		Slots1,
		Slots2,
		Slots3,
		Slots4,
		Black,
		GreenBar,
		YellowBar,
		RedBar,
		Badge,
		Cave,
		GameFreak
	};

	// The RGB macro: a colour with 5 bits per channel (0-31).
	// The same layout as the original: 15 bits packed into 2 bytes, red in the lowest bits (macros/gfx.asm)
	struct Rgb
	{
		u16 r : 5;
		u16 g : 5;
		u16 b : 5;
	};
	static_assert(sizeof(Rgb) == 2, "A Super Game Boy colour is 2 bytes");

	// A palette holds 1 colour per shade, from shade 0 (white) to shade 3 (black)
	struct SuperPalette
	{
		rsl::array<Rgb, rex::gfx::g_num_colors_per_palette> colors;
	};

	// ATTR_BLK control code: which 8x8 pixel areas of the screen a data set changes
	namespace attr_blk
	{
		constexpr u8 g_inside = BIT(0);  // the areas inside of the rectangle
		constexpr u8 g_border = BIT(1);  // the areas on the edge of the rectangle
		constexpr u8 g_outside = BIT(2); // the areas outside of the rectangle
	}

	// ATTR_BLK_DATA: a rectangle of 8x8 pixel areas and the palettes it gives the areas inside of it, on its edge and outside of it
	// Coordinates are in 8x8 pixel areas and inclusive
	struct AttrBlkData
	{
		u8 control;          // which areas get changed, see attr_blk
		u8 inside_palette;   // 0-3
		u8 border_palette;   // 0-3
		u8 outside_palette;  // 0-3
		rsl::pointu8 top_left;
		rsl::pointu8 bottom_right;
	};

	const SuperPalette& super_palette(SgbPalette palette);
}

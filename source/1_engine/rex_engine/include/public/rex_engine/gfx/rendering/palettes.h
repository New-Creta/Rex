#pragma once

#include "rex_engine/engine/types.h"

#include "glm/vec4.hpp"

#include "rex_std/string_view.h"

namespace rex
{
	namespace gfx
	{
		// Colours go through 2 steps before they end up on screen, the same way a Game Boy Color does it:
		//
		// 1) A colour index (0-3) stored in the tile data is mapped onto a shade (0-3) by a palette register
		//    (rBGP for the background, rOBP0 and rOBP1 for sprites). Games use these registers for fades and flashes.
		// 2) The shade is used to look up the final colour in a colour palette.
		//
		// The original Game Boy only had 1 colour palette, its 4 shades of grey.
		// A Game Boy Color has 8 colour palettes for the background and 8 for sprites.
		// Games written for the original Game Boy use background palette 0 and sprite palettes 0 and 1 (selected by rOBP0 and rOBP1).
		// Changing the colours of these palettes is all that's needed to recolour the game.
		//
		// On a Super Game Boy, there's a palette for every 8x8 pixel area of the screen, picking 1 of 4 colour palettes (see sgb in lcd_frame.h).
		// Those 4 palettes are background palettes 0-3. The Super Game Boy doesn't tell sprites and the background apart,
		// so sprites are coloured with the background palette of the area they're drawn in.

		// The number of colours in a single colour palette, one for each shade
		constexpr s32 g_num_colors_per_palette = 4;
		// The number of colour palettes available for the background and for sprites
		constexpr s32 g_num_color_palettes = 8;

		// The colour palettes used for rendering. Colours are stored as linear rgba in the range 0-1,
		// as the render targets convert to sRGB when they're written to.
		// Layout must match the Palettes cbuffer in palettes.hlsl
		struct ScreenPalettes
		{
			glm::vec4 bg[g_num_color_palettes * g_num_colors_per_palette];
			glm::vec4 obj[g_num_color_palettes * g_num_colors_per_palette];
		};

		// Load colour palettes from a json file. The file looks like this:
		// {
		//   "bg":  [ [ "#FFFFFF", "#AAAAAA", "#555555", "#000000" ] ],
		//   "obj": [ [ "#FFFFFF", "#AAAAAA", "#555555", "#000000" ], [ ... ] ]
		// }
		// Each palette lists its colours from shade 0 to shade 3, as they should appear on screen (sRGB).
		// Palettes that are not listed get the colours of the first palette of their kind.
		ScreenPalettes load_screen_palettes(rsl::string_view filepath);

		// Convert a colour as it appears on screen (sRGB, 0-255 per channel) into a linear colour usable in a palette
		glm::vec4 srgb_to_linear_color(u8 red, u8 green, u8 blue);
		// Convert a colour stored with 5 bits per channel (0-31 per channel), the way the Super Game Boy and Game Boy Color store them,
		// into a linear colour usable in a palette
		glm::vec4 rgb555_to_linear_color(u8 red, u8 green, u8 blue);
	}
}
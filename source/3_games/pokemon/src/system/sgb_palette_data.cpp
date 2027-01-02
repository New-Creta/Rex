#include "sgb_palette_data.h"

#include "rex_engine/diagnostics/assert.h"

#include "rex_std/bonus/utility.h"

namespace pokemon
{
	namespace
	{
		// SuperPalettes, data/sgb/sgb_palettes.asm (Red version)
		// Entries correspond to SgbPalette
		constexpr rsl::array g_super_palettes =
		{
			SuperPalette{ { { { 31,29,31 }, { 21,28,11 }, { 20,26,31 }, { 3,2,2 } } } },		// Route
			SuperPalette{ { { { 31,29,31 }, { 25,28,27 }, { 20,26,31 }, { 3,2,2 } } } },		// Pallet
			SuperPalette{ { { { 31,29,31 }, { 17,26,3 }, { 20,26,31 }, { 3,2,2 } } } },			// Viridian
			SuperPalette{ { { { 31,29,31 }, { 23,25,16 }, { 20,26,31 }, { 3,2,2 } } } },		// Pewter
			SuperPalette{ { { { 31,29,31 }, { 17,20,30 }, { 20,26,31 }, { 3,2,2 } } } },		// Cerulean
			SuperPalette{ { { { 31,29,31 }, { 27,20,27 }, { 20,26,31 }, { 3,2,2 } } } },		// Lavender
			SuperPalette{ { { { 31,29,31 }, { 30,18,0 }, { 20,26,31 }, { 3,2,2 } } } },			// Vermilion
			SuperPalette{ { { { 31,29,31 }, { 16,30,22 }, { 20,26,31 }, { 3,2,2 } } } },		// Celadon
			SuperPalette{ { { { 31,29,31 }, { 31,15,22 }, { 20,26,31 }, { 3,2,2 } } } },		// Fuchsia
			SuperPalette{ { { { 31,29,31 }, { 26,10,6 }, { 20,26,31 }, { 3,2,2 } } } },			// Cinnabar
			SuperPalette{ { { { 31,29,31 }, { 22,14,24 }, { 20,26,31 }, { 3,2,2 } } } },		// Indigo
			SuperPalette{ { { { 31,29,31 }, { 27,27,3 }, { 20,26,31 }, { 3,2,2 } } } },			// Saffron
			SuperPalette{ { { { 31,29,31 }, { 20,26,31 }, { 17,23,10 }, { 3,2,2 } } } },		// TownMap
			SuperPalette{ { { { 31,29,31 }, { 30,30,17 }, { 17,23,10 }, { 21,0,4 } } } },		// Logo1
			SuperPalette{ { { { 31,29,31 }, { 30,30,17 }, { 18,18,24 }, { 7,7,16 } } } },		// Logo2
			SuperPalette{ { { { 31,29,31 }, { 24,20,30 }, { 11,20,30 }, { 3,2,2 } } } },		// Pal0F
			SuperPalette{ { { { 31,29,31 }, { 30,22,17 }, { 16,14,19 }, { 3,2,2 } } } },		// MewMon
			SuperPalette{ { { { 31,29,31 }, { 18,20,27 }, { 11,15,23 }, { 3,2,2 } } } },		// BlueMon
			SuperPalette{ { { { 31,29,31 }, { 31,20,10 }, { 26,10,6 }, { 3,2,2 } } } },			// RedMon
			SuperPalette{ { { { 31,29,31 }, { 21,25,29 }, { 14,19,25 }, { 3,2,2 } } } },		// CyanMon
			SuperPalette{ { { { 31,29,31 }, { 27,22,24 }, { 21,15,23 }, { 3,2,2 } } } },		// PurpleMon
			SuperPalette{ { { { 31,29,31 }, { 28,20,15 }, { 21,14,9 }, { 3,2,2 } } } },			// BrownMon
			SuperPalette{ { { { 31,29,31 }, { 20,26,16 }, { 9,20,11 }, { 3,2,2 } } } },			// GreenMon
			SuperPalette{ { { { 31,29,31 }, { 30,22,24 }, { 28,15,21 }, { 3,2,2 } } } },		// PinkMon
			SuperPalette{ { { { 31,29,31 }, { 31,28,14 }, { 26,20,0 }, { 3,2,2 } } } },			// YellowMon
			SuperPalette{ { { { 31,29,31 }, { 26,21,22 }, { 15,15,18 }, { 3,2,2 } } } },		// GreyMon
			SuperPalette{ { { { 31,29,31 }, { 26,21,22 }, { 27,20,6 }, { 3,2,2 } } } },			// Slots1
			SuperPalette{ { { { 31,29,31 }, { 31,31,17 }, { 25,17,21 }, { 3,2,2 } } } },		// Slots2
			SuperPalette{ { { { 31,29,31 }, { 22,31,16 }, { 25,17,21 }, { 3,2,2 } } } },		// Slots3
			SuperPalette{ { { { 31,29,31 }, { 16,19,29 }, { 25,17,21 }, { 3,2,2 } } } },		// Slots4
			SuperPalette{ { { { 31,29,31 }, { 7,7,7 }, { 2,3,3 }, { 3,2,2 } } } },					// Black
			SuperPalette{ { { { 31,29,31 }, { 30,26,15 }, { 9,20,11 }, { 3,2,2 } } } },			// GreenBar
			SuperPalette{ { { { 31,29,31 }, { 30,26,15 }, { 26,20,0 }, { 3,2,2 } } } },			// YellowBar
			SuperPalette{ { { { 31,29,31 }, { 30,26,15 }, { 26,10,6 }, { 3,2,2 } } } },			// RedBar
			SuperPalette{ { { { 31,29,31 }, { 30,22,17 }, { 11,15,23 }, { 3,2,2 } } } },		// Badge
			SuperPalette{ { { { 31,29,31 }, { 21,14,9 }, { 18,24,22 }, { 3,2,2 } } } },			// Cave
			SuperPalette{ { { { 31,29,31 }, { 31,28,14 }, { 24,20,10 }, { 3,2,2 } } } },		// GameFreak
		};
		static_assert(g_super_palettes.size() == rsl::enum_refl::enum_count<SgbPalette>(), "There must be a super palette for every SgbPalette");
	}

	const SuperPalette& super_palette(SgbPalette palette)
	{
		REX_ASSERT_X(static_cast<s32>(palette) < rsl::enum_refl::enum_count<SgbPalette>(), "Invalid super palette {}", static_cast<s32>(palette));
		return g_super_palettes[static_cast<s32>(palette)];
	}
}

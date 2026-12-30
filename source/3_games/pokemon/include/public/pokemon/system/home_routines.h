#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/rendering/lcd.h"

namespace pokemon
{
	// The original game's own values and routines for the LCD, found in its home folder.
	// What works the same for every Game Boy game is in rex::gfx::Lcd

	// The value the original game sets rLCDC to when it boots (rLCDC_DEFAULT in home/init.asm)
	constexpr rex::gfx::LcdControlRegister default_lcd_control()
	{
		rex::gfx::LcdControlRegister lcdc{};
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
	constexpr rex::gfx::LcdControlRegister g_lcdc_default = default_lcd_control();

	// ClearBgMap: fill a tile map with spaces, dstOffsetInVram is vBGMap0 or vBGMap1
	void clear_bg_map(rex::gfx::Lcd& lcd, u16 dstOffsetInVram);

	// GBPalNormal, home/palettes.asm: the palettes most screens are drawn with. Leaves the second sprite palette as it is
	void use_gb_pal_normal(rex::gfx::Lcd& lcd);
	// GBPalWhiteOut, home/palettes.asm: turn every colour white, which hides everything on the screen
	void use_gb_pal_white_out(rex::gfx::Lcd& lcd);
	// LoadGBPal, home/fade.asm: the palettes used when nothing is faded or darkened.
	// The same as use_gb_pal_normal, but this sets the second sprite palette as well
	void use_gb_pal_default(rex::gfx::Lcd& lcd);
}

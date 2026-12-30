#include "pokemon/system/home_routines.h"

#include "pokemon/constants/render_constants.h"
#include "pokemon/system/vram.h"

#include "rex_engine/diagnostics/assert.h"

namespace pokemon
{
	void clear_bg_map(rex::gfx::Lcd& lcd, u16 dstOffsetInVram)
	{
		REX_ASSERT_X(dstOffsetInVram == vram::vBGMap0 || dstOffsetInVram == vram::vBGMap1, "Offset {:#06x} isn't the start of a tile map", dstOffsetInVram);
		lcd.fill_tile_ids(dstOffsetInVram, constants::chars::space, rex::gfx::lcd::g_bg_map_size);
	}

	void use_gb_pal_normal(rex::gfx::Lcd& lcd)
	{
		using rex::gfx::PaletteRegister;
		rex::gfx::LcdRegisters registers = lcd.registers();
		registers.bg_palette = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
		registers.obj_palette0 = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_light, constants::g_shade_white, constants::g_shade_white);
		lcd.set_registers(registers);
	}

	void use_gb_pal_white_out(rex::gfx::Lcd& lcd)
	{
		using rex::gfx::PaletteRegister;
		rex::gfx::LcdRegisters registers = lcd.registers();
		registers.bg_palette = PaletteRegister::from_shades(constants::g_shade_white, constants::g_shade_white, constants::g_shade_white, constants::g_shade_white);
		registers.obj_palette0 = registers.bg_palette;
		registers.obj_palette1 = registers.bg_palette;
		lcd.set_registers(registers);
	}

	void use_gb_pal_default(rex::gfx::Lcd& lcd)
	{
		// FadePal4, home/fade.asm
		using rex::gfx::PaletteRegister;
		rex::gfx::LcdRegisters registers = lcd.registers();
		registers.bg_palette = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
		registers.obj_palette0 = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_light, constants::g_shade_white, constants::g_shade_white);
		registers.obj_palette1 = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_white, constants::g_shade_white);
		lcd.set_registers(registers);
	}
}

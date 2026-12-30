#include "pokemon/game_state/copyright_state.h"

namespace pokemon
{
	namespace
	{
		// The frames on which something happens, see PlayShootingStar
		constexpr s32 g_load_copyright_frame = 3;                                 // ClearScreen waits 3 frames (Delay3)
		constexpr s32 g_clear_copyright_frame = g_load_copyright_frame + 180;    // the copyright is shown for 180 frames
		constexpr s32 g_finished_frame = g_clear_copyright_frame + 3;            // ClearScreen waits 3 frames (Delay3)

		// CopyrightTextString, engine/movie/title.asm
		constexpr rex::TileID g_copyright_text[3][17] =
		{
			{ 0x60,0x61,0x62,0x61,0x63,0x61,0x64,0x7F,0x65,0x66,0x67,0x68,0x69,0x6A },                // �'95.'96.'98 Nintendo
			{ 0x60,0x61,0x62,0x61,0x63,0x61,0x64,0x7F,0x6B,0x6C,0x6D,0x6E,0x6F,0x70,0x71,0x72 },      // �'95.'96.'98 Creatures inc.
			{ 0x60,0x61,0x62,0x61,0x63,0x61,0x64,0x7F,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x7B }, // �'95.'96.'98 GAME FREAK inc.
		};
		constexpr s32 g_copyright_text_length[3] = { 14, 16, 17 };
	}

	CopyrightState::CopyrightState(GameContext& ctx)
		: StateTask(
			[this]() { begin(); },
			[this](s32 frameIdx) { return tick(frameIdx); },
			[this]() { end(); }
		)
		, m_ctx(ctx)
	{

	}

	void CopyrightState::begin()
	{
		// PlayShootingStar
		m_ctx.palettes.run(SetPal::GameFreakIntro);
	}
	GameState CopyrightState::tick(s32 frameIdx)
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		ScreenTileMap& screen_tile_map = m_ctx.screen_tile_map;

		switch (frameIdx)
		{
		case 0:
			// LoadCopyrightAndTextBoxTiles
			lcd.set_window_y(0);
			screen_tile_map.clear_screen();
			break;
		case g_load_copyright_frame:
		{
			// LoadTextBoxTilePatterns
			m_ctx.gfx.load_into_vram(lcd, vram::vChars2 + tiles_to_bytes(0x60), "Pokemon/gfx/font/font_extra.png");
			load_copyright_tiles();
			screen_tile_map.transfer_bg_map();

			rex::gfx::LcdRegisters registers = lcd.registers();
			registers.bg_palette = rex::gfx::PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
			lcd.set_registers(registers);
			break;
		}
		case g_clear_copyright_frame:
			screen_tile_map.clear_screen();
			break;
		case g_finished_frame:
			return GameState::BlackBorders;
		default:
			break;
		}

		return GameState::Copyright;
	}
	void CopyrightState::end()
	{

	}

	void CopyrightState::load_copyright_tiles()
	{
		// LoadCopyrightTiles: copyright.2bpp and gamefreak_inc.2bpp are next to each other in ROM and copied together
		s32 num_tiles = m_ctx.gfx.load_into_vram(m_ctx.lcd, vram::vChars2 + tiles_to_bytes(0x60), "Pokemon/gfx/splash/copyright.png");
		m_ctx.gfx.load_into_vram(m_ctx.lcd, vram::vChars2 + tiles_to_bytes(0x60 + num_tiles), "Pokemon/gfx/title/gamefreak_inc.png");

		// hlcoord 2, 7 and PlaceString, "next" moves 2 rows down
		for (s32 line = 0; line < 3; ++line)
		{
			rex::TileID* dst = m_ctx.screen_tile_map.screen_tile_id(2, 7 + line * 2);
			for (s32 i = 0; i < g_copyright_text_length[line]; ++i)
			{
				dst[i] = g_copyright_text[line][i];
			}
		}
	}
}

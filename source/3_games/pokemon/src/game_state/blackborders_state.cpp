#include "pokemon/game_state/blackborders_state.h"

#include "rex_engine/diagnostics/assert.h"

namespace pokemon
{
	namespace lcd = rex::gfx::lcd;

	namespace
	{
		// The black bars are shown for 64 frames before the shooting star starts
		constexpr s32 g_black_borders_finished_frame = 64;
	}

	BlackBordersState::BlackBordersState(GameContext& ctx)
		: StateTask(
			[this]() { begin(); },
			[this](s32 frameIdx) { return tick(frameIdx); },
			[this]() { end(); }
		)
		, m_ctx(ctx)
	{

	}

	void BlackBordersState::begin()
	{

	}
	GameState BlackBordersState::tick(s32 frameIdx)
	{
		if (frameIdx == 0)
		{
			rex::gfx::Lcd& lcd = m_ctx.lcd;

			lcd.disable_lcd();
			intro_draw_black_bars();
			load_intro_graphics();
			lcd.enable_lcd();

			rex::gfx::LcdRegisters registers = lcd.registers();
			registers.lcdc.window_enable = false;
			registers.lcdc.bg_tile_map_1 = true;
			lcd.set_registers(registers);
		}

		if (frameIdx == g_black_borders_finished_frame)
		{
			return GameState::GamefreakLogo;
		}

		return GameState::BlackBorders;
	}
	void BlackBordersState::end()
	{

	}

	void BlackBordersState::intro_draw_black_bars()
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		ScreenTileMap& screen_tile_map = m_ctx.screen_tile_map;

		// IntroClearScreen
		lcd.fill_tile_ids(vram::vBGMap1, 0, g_bg_map_width * constants::g_screen_height_in_tiles);

		// IntroPlaceBlackTiles
		auto place_black_tiles = [](rex::TileID* dst, s32 count)
			{
				for (s32 i = 0; i < count; ++i)
				{
					dst[i] = 1;
				}
			};

		place_black_tiles(screen_tile_map.screen_tile_id(0, 0), constants::g_screen_width_in_tiles * 4);
		place_black_tiles(screen_tile_map.screen_tile_id(0, 14), constants::g_screen_width_in_tiles * 4);
		lcd.fill_tile_ids(vram::vBGMap1, 1, g_bg_map_width * 4);
		lcd.fill_tile_ids(vram::vBGMap1 + 14 * g_bg_map_width, 1, g_bg_map_width * 4);
		screen_tile_map.transfer_bg_map();
	}

	void BlackBordersState::load_intro_graphics()
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		const GfxLibrary& gfx = m_ctx.gfx;

		// FightIntroBackMon: gengar.2bpp followed by a blank tile
		rsl::vector<u8> back_mon = gfx.load("Pokemon/gfx/intro/gengar.png");
		back_mon.resize(back_mon.size() + lcd::g_num_bytes_per_tile, 0);

		// GameFreakIntro: gamefreak_presents.2bpp, gamefreak_logo.2bpp followed by a blank tile
		rsl::vector<u8> game_freak_intro = gfx.load("Pokemon/gfx/splash/gamefreak_presents.png");
		rsl::vector<u8> game_freak_logo = gfx.load("Pokemon/gfx/splash/gamefreak_logo.png");
		game_freak_intro.insert(game_freak_intro.end(), game_freak_logo.begin(), game_freak_logo.end());
		game_freak_intro.resize(game_freak_intro.size() + lcd::g_num_bytes_per_tile, 0);

		// FightIntroFrontMon: red_nidorino_1-3.2bpp
		rsl::vector<u8> front_mon = gfx.load("Pokemon/gfx/intro/red_nidorino_1.png");
		const rsl::string_view next_frames[] = { "Pokemon/gfx/intro/red_nidorino_2.png", "Pokemon/gfx/intro/red_nidorino_3.png" };
		for (rsl::string_view path : next_frames)
		{
			rsl::vector<u8> frame = gfx.load(path);
			front_mon.insert(front_mon.end(), frame.begin(), frame.end());
		}

		REX_ASSERT_X(back_mon.size() + game_freak_intro.size() <= tiles_to_bytes(lcd::g_num_tiles_per_block), "Intro graphics don't fit in vChars2");

		lcd.write_tile_data(vram::vChars2, back_mon.data(), back_mon.size());
		lcd.write_tile_data(vram::vChars2 + back_mon.size(), game_freak_intro.data(), game_freak_intro.size());
		lcd.write_tile_data(vram::vChars1, game_freak_intro.data(), game_freak_intro.size());
		lcd.write_tile_data(vram::vChars0, front_mon.data(), front_mon.size());
	}
}

#include "pokemon/game_session.h"

#include "rex_engine/cmdline/cmdline.h"
#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/diagnostics/log.h"

#include "rex_engine/gfx/rendering/palettes.h"
#include "rex_engine/gfx/rendering/scene_renderer_2d.h"

#include "pokemon/game_state/battle_state.h"
#include "pokemon/game_state/blackborders_state.h"
#include "pokemon/game_state/copyright_state.h"
#include "pokemon/game_state/fight_scene_state.h"
#include "pokemon/game_state/gamefreak_logo_state.h"
#include "pokemon/game_state/oak_intro_state.h"
#include "pokemon/game_state/overworld_state.h"
#include "pokemon/game_state/start_menu_state.h"
#include "pokemon/game_state/title_screen_state.h"

namespace pokemon
{
	DEFINE_LOG_CATEGORY(LogGameSession);

	namespace
	{
		// A state that finishes hands over to the next state within the same frame,
		// the same way the original game's code flows from one routine into the next.
		// No frame of the original game goes through this many states.
		constexpr s32 g_max_state_transitions_per_frame = 8;
	}

	GameSession::GameSession()
		: m_hw()
		, m_joypad()
		, m_gfx()
		, m_sgb(m_hw)
		, m_palette_commands(m_sgb)
		, m_ctx{ m_hw, m_joypad, m_gfx, m_palette_commands }
		, m_clock()
		, m_state_info()
	{
		init_globals();
		init_hardware();
		init_state_tree();
	}
	GameSession::~GameSession()
	{
		rex::gfx::scene_renderer::instance()->set_lcd_frame(nullptr);
	}

	void GameSession::post_init()
	{
		m_state_tree.at(m_state_info.state)->begin();
	}

	void GameSession::update()
	{
		const s32 num_frames = m_clock.advance();
		for (s32 i = 0; i < num_frames; ++i)
		{
			run_frame();
		}
	}

	void GameSession::init_globals()
	{
		// The colours of the original Game Boy, used until the game sends its first palette command to the Super Game Boy
		rex::gfx::scene_renderer::instance()->set_palettes(rex::gfx::load_screen_palettes("Pokemon/palettes/dmg.json"));

		// The screen shows the emulated LCD, unless a game state says otherwise
		rex::gfx::scene_renderer::instance()->set_lcd_frame(m_hw.lcd());
	}
	void GameSession::init_hardware()
	{
		// Init, home/init.asm
		m_hw.set_bg_scroll_x(0);
		m_hw.set_bg_scroll_y(0);
		// The window is a second layer, drawn on top of the background. Nothing should show up in it yet, so start with it hidden.
		// This only sets the position for the next frame (hWY), end_frame() copies it into the register (rWY)
		m_hw.hide_window();

		m_hw.clear_bg_map(vram::vBGMap0);
		m_hw.clear_bg_map(vram::vBGMap1);

		rex::gfx::LcdRegisters registers = m_hw.registers();
		// The window covers the screen from line wy down to the bottom. The screen's lines are 0-143, so at 144 it starts right below the screen
		// and none of it is visible. hide_window does the same for the frames after this, this hides it until the first end_frame().
		// g_lcdc_default keeps the window turned on, the game hides and shows it by moving it instead of turning it off and on
		registers.wy = 144;
		// wx is the window's left edge plus 7, that's how the Game Boy's hardware works. So 7 lines the window up with the left edge of the screen.
		// It has no effect while the window is hidden, but it means the game only has to change wy to show a window covering the full width
		registers.wx = 7;
		registers.lcdc = g_lcdc_default;
		m_hw.set_registers(registers);

		m_hw.set_bg_map_transfer_dest(vram::vBGMap1);

		// predef LoadSGB
		m_sgb.load();
	}
	void GameSession::init_state_tree()
	{
		// Original Pokemon game loop:
		//
		// Intro
		// -> Copyright
		// -> Gamefreak logo
		//		-> Shooting start from top right to bottom left
		//		-> Flash of gamefreak logo
		//		-> Load small stars
		// -> Gangar + Nidorino fight
		//
		// Title Screen
		// -> loops through pokemon, awaiting user input
		//
		// Main Menu
		// -> detects if an existing save is present
		// -> if so add "continue" to main menu and loads main menu
		// -> if not, load Prof oak intro and goes through that
		//
		// Overworld loop
		// -> To much to go into detail, but this the main game loop
		//
		// Battle loop
		// -> Is loaded on top of overworld loop
		// -> Keeps looping until battle has finished

		m_state_info.state = rex::cmdline::instance()->get_argument("SkipFrontend")
			? GameState::Overworld
			: GameState::Copyright;

		m_state_tree.emplace(GameState::Copyright, rsl::make_unique<CopyrightState>(m_ctx));
		m_state_tree.emplace(GameState::BlackBorders, rsl::make_unique<BlackBordersState>(m_ctx));
		m_state_tree.emplace(GameState::GamefreakLogo, rsl::make_unique<GamefreakLogoState>(m_ctx));
		m_state_tree.emplace(GameState::Fight, rsl::make_unique<FightSceneState>(m_ctx));
		m_state_tree.emplace(GameState::TitleScreen, rsl::make_unique<TitleScreenState>(m_ctx));
		m_state_tree.emplace(GameState::StartMenu, rsl::make_unique<StartMenuState>(m_ctx));
		m_state_tree.emplace(GameState::OakIntro, rsl::make_unique<OakIntroState>());
		m_state_tree.emplace(GameState::Overworld, rsl::make_unique<OverworldState>(m_ctx));
		m_state_tree.emplace(GameState::Battle, rsl::make_unique<BattleState>());
	}

	void GameSession::run_frame()
	{
		m_hw.begin_frame();

		for (s32 i = 0; i < g_max_state_transitions_per_frame; ++i)
		{
			StateTask& current_state_task = *m_state_tree.at(m_state_info.state);
			GameState next_state = current_state_task.tick(m_state_info.num_frames_active);

			if (next_state == m_state_info.state)
			{
				m_state_info.num_frames_active++;
				break;
			}

			transition_to(next_state);
		}

		// VBlank: copy the scroll and window position and the sprites the game code set up this frame to the LCD
		m_hw.end_frame();
	}

	void GameSession::transition_to(GameState nextState)
	{
		REX_INFO(LogGameSession, "Transition from game state '{}' -> '{}'", rsl::enum_refl::enum_name(m_state_info.state), rsl::enum_refl::enum_name(nextState));

		m_state_tree.at(m_state_info.state)->end();
		m_state_info.state = nextState;
		m_state_info.num_frames_active = 0;
		m_state_tree.at(m_state_info.state)->begin();
	}
}

#include "pokemon/game_session.h"

#include "rex_engine/cmdline/cmdline.h"
#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/diagnostics/log.h"
#include "rex_engine/engine/engine.h"
#include "rex_engine/frameinfo/frameinfo.h"

#include "rex_engine/gfx/rendering/palettes.h"
#include "rex_engine/gfx/rendering/scene_renderer_2d.h"

#include "rex_std/algorithm.h"

#include "pokemon/game_state/battle_state.h"
#include "pokemon/game_state/blackborders_state.h"
#include "pokemon/game_state/copyright_state.h"
#include "pokemon/game_state/fight_scene_state.h"
#include "pokemon/game_state/gamefreak_logo_state.h"
#include "pokemon/game_state/oak_intro_state.h"
#include "pokemon/game_state/overworld_state.h"
#include "pokemon/game_state/start_menu_state.h"
#include "pokemon/game_state/title_screen_state.h"
#include "pokemon/system/home_routines.h"

namespace pokemon
{
	DEFINE_LOG_CATEGORY(LogGameSession);

	namespace
	{
		// The Game Boy's CPU runs at 4194304 Hz and it takes 70224 cycles to draw a single frame
		constexpr f32 g_gameboy_frames_per_second = 59.73f;

		// The original game never skips a frame, if we hitch (eg. while loading), don't try to catch up with all the time that passed
		constexpr f32 g_max_pending_frames = 4.0f;

		// A state that finishes hands over to the next state within the same frame,
		// the same way the original game's code flows from one routine into the next.
		// No frame of the original game goes through this many states.
		constexpr s32 g_max_state_transitions_per_frame = 8;
	}

	GameSession::GameSession()
		: m_lcd()
		, m_screen_tile_map(m_lcd)
		, m_input()
		, m_gfx()
		, m_sgb(m_lcd)
		, m_palette_commands(m_sgb)
		, m_ctx{ m_lcd, m_screen_tile_map, m_input, m_gfx, m_palette_commands }
		, m_num_pending_frames(0.0f)
		, m_active_state()
	{
		init_globals();
		init_lcd();
		init_state_tree();
	}
	GameSession::~GameSession()
	{
		rex::gfx::scene_renderer::instance()->set_lcd(nullptr);
	}

	void GameSession::post_init()
	{
		enter_state(m_active_state.state);
	}

	void GameSession::update()
	{
		const rex::DeltaTime& delta_time = rex::engine::instance()->frame_info().delta_time();
		m_num_pending_frames += delta_time.to_seconds() * g_gameboy_frames_per_second;
		m_num_pending_frames = rsl::clamp_max(m_num_pending_frames, g_max_pending_frames);

		if (m_num_pending_frames < 1.0f)
		{
			return;
		}

		// Never run more than 1 frame per update, otherwise all of them would see the same input.
		// If there are more pending, the next updates catch up
		m_num_pending_frames -= 1.0f;
		run_frame();
		m_input.end_frame();
	}

	void GameSession::init_globals()
	{
		// The colours of the original Game Boy, used until the game sends its first palette command to the Super Game Boy
		rex::gfx::scene_renderer::instance()->set_palettes(rex::gfx::load_screen_palettes("Pokemon/palettes/dmg.json"));

		// The screen shows the emulated LCD, unless a game state says otherwise
		rex::gfx::scene_renderer::instance()->set_lcd(&m_lcd);
	}
	void GameSession::init_lcd()
	{
		// Init, home/init.asm
		m_lcd.set_bg_scroll_x(0);
		m_lcd.set_bg_scroll_y(0);
		// The window is a second layer, drawn on top of the background. Nothing should show up in it yet, so start with it hidden.
		//
		// The window covers the screen from line wy down to the bottom. The screen's lines are 0-143, so hide_window puts it at line 144,
		// right below the screen, and none of it is visible.
		// The game hides and shows the window by moving it instead of turning it off and on, g_lcdc_default below keeps it turned on
		m_lcd.hide_window();

		clear_bg_map(m_lcd, vram::vBGMap0);
		clear_bg_map(m_lcd, vram::vBGMap1);

		rex::gfx::LcdRegisters registers = m_lcd.registers();
		// wx is the window's left edge plus 7, that's how the Game Boy's hardware works. So 7 lines the window up with the left edge of the screen.
		// It has no effect while the window is hidden, but it means the game only has to change wy to show a window covering the full width
		registers.wx = 7;
		registers.lcdc = g_lcdc_default;
		m_lcd.set_registers(registers);

		m_screen_tile_map.set_bg_map_transfer_dest(vram::vBGMap1);

		// predef LoadSGB
		if (rex::cmdline::instance()->get_argument("DisableSuperGameBoy") ? false : true)
		{
			m_sgb.load();
		}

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

		m_active_state.state = rex::cmdline::instance()->get_argument("SkipFrontend")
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
		m_lcd.begin_frame();

		for (s32 i = 0; i < g_max_state_transitions_per_frame; ++i)
		{
			m_active_state.program.run_frame();

			if (!m_active_state.program.is_finished())
			{
				break;
			}

			transition_to(m_state_tree.at(m_active_state.state)->next_state());
		}
	}

	void GameSession::enter_state(GameState state)
	{
		m_active_state.state = state;

		// The steps of the previous state refer to that state, remove them before the new state adds its own
		m_active_state.program.clear();

		StateTask& state_task = *m_state_tree.at(m_active_state.state);
		state_task.begin();
		state_task.build_program(m_active_state.program);
	}

	void GameSession::transition_to(GameState nextState)
	{
		REX_INFO(LogGameSession, "Transition from game state '{}' -> '{}'", rsl::enum_refl::enum_name(m_active_state.state), rsl::enum_refl::enum_name(nextState));

		// Leave the old state
		m_state_tree.at(m_active_state.state)->end();

		// Enter the new state
		enter_state(nextState);
	}
}

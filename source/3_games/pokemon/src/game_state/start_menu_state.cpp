#include "pokemon/game_state/start_menu_state.h"

#include "rex_engine/diagnostics/log.h"

namespace pokemon
{
	DEFINE_LOG_CATEGORY(LogStartMenu);

	namespace
	{
		constexpr rsl::string_view g_main_menu_loop_label = "MainMenu.mainMenuLoop";
		constexpr rsl::string_view g_handle_menu_input_loop_label = "HandleMenuInput.loop1";
		constexpr rsl::string_view g_exit_label = "MainMenu.exit";

		constexpr u8 g_no_save_file = 1;
	}

	StartMenuState::StartMenuState(GameContext& ctx)
		: StateTask(
			[this]() { begin(); },
			[this](s32 frameIdx) { return tick(frameIdx); },
			[this]() { end(); }
		)
		, m_ctx(ctx)
		, m_program()
		, m_next_state(GameState::StartMenu)
		, m_save_file_status(g_no_save_file)
		, m_current_menu_item(0)
		, m_last_menu_item(0)
		, m_max_menu_item(0)
		, m_top_menu_item_x(0)
		, m_top_menu_item_y(0)
		, m_menu_watched_keys(0)
		, m_tile_behind_cursor(constants::chars::space)
		, m_menu_input_result(0)
	{

	}

	void StartMenuState::begin()
	{
		m_next_state = GameState::StartMenu;
		build_program();
	}
	GameState StartMenuState::tick(s32 /*frameIdx*/)
	{
		m_program.run_frame();

		return m_program.is_finished()
			? m_next_state
			: GameState::StartMenu;
	}
	void StartMenuState::end()
	{
		m_program.clear();
	}

	void StartMenuState::build_program()
	{
		Hardware& hw = m_ctx.hw;
		FrameProgram& program = m_program;

		// Check save file
		// Save files aren't supported yet, so there's never a CONTINUE option
		program.add_instant([this]() { m_save_file_status = g_no_save_file; });

		program.add_label(g_main_menu_loop_label);
		program.add_delay_frames(20);
		program.add_instant([&hw]() { hw.clear_screen(); });
		add_delay3(program);
		program.add_instant([this, &hw]()
			{
				m_ctx.palettes.run_default();

				// LoadTextBoxTilePatterns and LoadFontTilePatterns
				m_ctx.gfx.load_into_vram(hw, vram::vChars2 + tiles_to_bytes(0x60), "Pokemon/gfx/font/font_extra.png");
				m_ctx.gfx.load_into_vram(hw, vram::vFont, "Pokemon/gfx/font/font.png");

				// .noSaveFile
				hw.draw_text_box_border(ScreenTileCoord(0, 0), 4, 13);
				hw.draw_string(ScreenTileCoord(2, 2), "NEW GAME\nOPTION");

				m_current_menu_item = 0;
				m_last_menu_item = 0;
				m_top_menu_item_x = 1;
				m_top_menu_item_y = 2;
				m_menu_watched_keys = A_BUTTON | B_BUTTON | START;
				m_max_menu_item = m_save_file_status;
			});

		add_handle_menu_input();

		program.add_instant([this]()
			{
				// if B was pressed, go back to the title screen
				if (m_menu_input_result & B_BUTTON)
				{
					exit_to(GameState::TitleScreen);
				}
			});
		program.add_delay_frames(20);
		program.add_instant([this]()
			{
				// If there's no save file, increment the current menu item so that the numbers
				// are the same whether or not there's a save file.
				u8 item = m_current_menu_item;
				if (m_save_file_status != 2)
				{
					++item;
				}

				if (item == 1)
				{
					// StartNewGame
					exit_to(GameState::OakIntro);
					return;
				}

				// DisplayOptionMenu
				REX_WARN(LogStartMenu, "The option menu is not implemented yet");
				m_program.jump(g_main_menu_loop_label);
			});

		program.add_label(g_exit_label);
	}

	void StartMenuState::add_handle_menu_input()
	{
		FrameProgram& program = m_program;

		program.add_label(g_handle_menu_input_loop_label);
		program.add_instant([this]() { place_menu_cursor(); });
		add_delay3(program);

		// .loop2: poll the joypad every frame until a key gets pressed
		program.add([this](s32)
			{
				// JoypadLowSensitivity
				m_ctx.joypad.poll();
				const u8 pressed = m_ctx.joypad.pressed();
				if (pressed == 0)
				{
					return StepResult::Wait;
				}

				if (pressed & D_UP)
				{
					if (m_current_menu_item > 0)
					{
						--m_current_menu_item;
					}
				}
				else if (pressed & D_DOWN)
				{
					if (m_current_menu_item + 1 <= m_max_menu_item)
					{
						++m_current_menu_item;
					}
				}

				// does the menu care about any of the pressed keys?
				if ((m_menu_watched_keys & pressed) == 0)
				{
					m_program.jump(g_handle_menu_input_loop_label);
					return StepResult::Next;
				}

				m_menu_input_result = pressed;
				return StepResult::Next;
			});
	}

	void StartMenuState::place_menu_cursor()
	{
		// Menus are double spaced, every item is 2 rows apart
		Hardware& hw = m_ctx.hw;

		// clear the arrow next to the previously selected menu item
		u8* last = hw.screen_tile_id(m_top_menu_item_x, m_top_menu_item_y + m_last_menu_item * 2);
		if (*last == constants::chars::cursor)
		{
			*last = m_tile_behind_cursor;
		}

		u8* current = hw.screen_tile_id(m_top_menu_item_x, m_top_menu_item_y + m_current_menu_item * 2);
		m_tile_behind_cursor = *current;
		*current = constants::chars::cursor;
		m_last_menu_item = m_current_menu_item;
	}

	void StartMenuState::exit_to(GameState nextState)
	{
		m_next_state = nextState;
		m_program.jump(g_exit_label);
	}
}

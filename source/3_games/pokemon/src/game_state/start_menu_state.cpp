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
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		ScreenTileMap& screen_tile_map = m_ctx.screen_tile_map;
		FrameProgram& program = m_program;

		// MainMenu, engine/menus/main_menu.asm
		//
		// How the screen is drawn
		// -----------------------
		// The menu is drawn into the tile map (see ScreenTileMap::screen_tile_id) and copied into a bg map with transfer_bg_map.
		// The title screen leaves the hardware so that this ends up in the window:
		// - The title screen's last copy goes to vBGMap1, so transfer_bg_map copies into vBGMap1 here.
		// - Which bg map the window is drawn from isn't fixed, rLCDC picks it (LcdControlRegister::window_tile_map_1).
		//   The title screen runs with g_lcdc_default, which draws the window from vBGMap1 and has the window turned on.
		// - The title screen moved the window to line 0 (hWY), so the window covers the whole screen.
		// So the menu shows through the window, covering the background (vBGMap0, which the title screen left empty).
		//
		// The menu, in tiles: a text box with its top left corner at (0, 0), 15x6 tiles including its border,
		// "NEW GAME" on row 2 and "OPTION" on row 4, both starting at column 2. The cursor goes in column 1, next to the selected item.
		//
		// The program runs step by step, every frame running steps until one waits (see FrameProgram).

		// Step: check save file.
		// Save files aren't supported yet, so there's never a CONTINUE option
		program.add_instant([this]() { m_save_file_status = g_no_save_file; });

		// .mainMenuLoop: the menu is drawn from scratch every time it's shown, also when coming back from the option menu
		program.add_label(g_main_menu_loop_label);
		// Step: wait 20 frames
		program.add_delay_frames(20);
		// Step: empty the screen
		program.add_instant([&screen_tile_map]() { screen_tile_map.clear_screen(); });
		// ClearScreen's Delay3
		add_delay3(program);
		// Step: draw the menu.
		program.add_instant([this, &lcd, &screen_tile_map]()
			{
				// The default Super Game Boy colours
				m_ctx.palettes.run_default();

				// LoadTextBoxTilePatterns and LoadFontTilePatterns: the text box border tiles and the font.
				// The title screen put its own graphics in those places, so they have to be loaded again before drawing text
				m_ctx.gfx.load_into_vram(lcd, vram::vChars2 + tiles_to_bytes(0x60), "Pokemon/gfx/font/font_extra.png");
				m_ctx.gfx.load_into_vram(lcd, vram::vFont, "Pokemon/gfx/font/font.png");

				// .noSaveFile: the text box, 4x13 tiles on the inside, and the 2 menu items
				screen_tile_map.draw_text_box_border(ScreenTileCoord(0, 0), 4, 13);
				screen_tile_map.draw_string(ScreenTileCoord(2, 2), "NEW GAME\nOPTION");
				screen_tile_map.transfer_bg_map();

				// Set up the menu for HandleMenuInput: the first item is selected, the cursor of the top item goes at (1, 2),
				// A, B and Start finish the menu, and the items are 0 to m_max_menu_item.
				// Without a save file that's 0 (NEW GAME) and 1 (OPTION)
				m_current_menu_item = 0;
				m_last_menu_item = 0;
				m_top_menu_item_x = 1;
				m_top_menu_item_y = 2;
				m_menu_watched_keys = A_BUTTON | B_BUTTON | START;
				m_max_menu_item = m_save_file_status;
			});

		// Steps: HandleMenuInput, move the cursor with Up and Down until A, B or Start is pressed
		add_handle_menu_input();

		// Step: if B was pressed, go back to the title screen
		program.add_instant([this]()
			{
				// if B was pressed, go back to the title screen
				if (m_menu_input_result & B_BUTTON)
				{
					exit_to(GameState::TitleScreen);
				}
			});
		// Step: A or Start was pressed, wait 20 frames
		program.add_delay_frames(20);
		// Step: act on the selected item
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

				// DisplayOptionMenu, then draw the main menu again
				REX_WARN(LogStartMenu, "The option menu is not implemented yet");
				m_program.jump(g_main_menu_loop_label);
			});

		// The menu is done, tick() returns m_next_state once the program reaches its end
		program.add_label(g_exit_label);
	}

	void StartMenuState::add_handle_menu_input()
	{
		FrameProgram& program = m_program;

		// .loop1: every time the selected item changes, the program comes back here to move the cursor
		program.add_label(g_handle_menu_input_loop_label);
		// Step: put the cursor next to the selected item, removing it from the item it was next to
		program.add_instant([this]() { place_menu_cursor(); });
		// The Delay3 the original does after placing the cursor, kept so the timing matches
		add_delay3(program);

		// Step, .loop2: poll the joypad every frame until a key gets pressed.
		// Up and Down change the selected item, staying within the items. Those keys aren't watched,
		// so the program goes back to .loop1 to move the cursor. A watched key (A, B or Start) finishes the menu input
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
		ScreenTileMap& screen_tile_map = m_ctx.screen_tile_map;

		// clear the arrow next to the previously selected menu item
		rex::TileID* last = screen_tile_map.screen_tile_id(m_top_menu_item_x, m_top_menu_item_y + m_last_menu_item * 2);
		if (*last == constants::chars::cursor)
		{
			*last = m_tile_behind_cursor;
		}

		rex::TileID* current = screen_tile_map.screen_tile_id(m_top_menu_item_x, m_top_menu_item_y + m_current_menu_item * 2);
		m_tile_behind_cursor = *current;
		*current = constants::chars::cursor;
		m_last_menu_item = m_current_menu_item;
		screen_tile_map.transfer_bg_map();
	}

	void StartMenuState::exit_to(GameState nextState)
	{
		m_next_state = nextState;
		m_program.jump(g_exit_label);
	}
}

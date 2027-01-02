#include "pokemon/game_state/start_menu_state.h"

#include "rex_engine/diagnostics/log.h"
#include "rex_engine/engine/asset_db.h"
#include "rex_engine/input/active_input_mappings.h"

namespace pokemon
{
	DEFINE_LOG_CATEGORY(LogStartMenu);

	namespace
	{
		constexpr rsl::string_view g_main_menu_loop_label = "MainMenu.mainMenuLoop";
		constexpr rsl::string_view g_handle_menu_input_loop_label = "HandleMenuInput.loop1";

		constexpr u8 g_no_save_file = 1;
	}

	StartMenuState::StartMenuState(GameContext& ctx)
		: m_ctx(ctx)
		, m_next_state(GameState::StartMenu)
		, m_input_mapping(rex::asset_db::instance()->load<rex::InputMapping>("Pokemon/inputs/start_menu.json"))
		, m_save_file_status(g_no_save_file)
		, m_current_menu_item(0)
		, m_last_menu_item(0)
		, m_max_menu_item(0)
		, m_top_menu_item_x(0)
		, m_top_menu_item_y(0)
		, m_tile_behind_cursor(constants::chars::space)
	{

	}
	StartMenuState::~StartMenuState()
	{
		stop_accepting_input();
	}

	void StartMenuState::build_program(FrameProgram& program)
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		ScreenTileMap& screen_tile_map = m_ctx.screen_tile_map;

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
		// Step: draw the menu.
		program.add_instant([this, &lcd, &screen_tile_map]()
			{
				// The default Super Game Boy colours
				m_ctx.palettes.use_default_scene();

				// LoadTextBoxTilePatterns and LoadFontTilePatterns: the text box border tiles and the font.
				// The title screen put its own graphics in those places, so they have to be loaded again before drawing text
				m_ctx.gfx.load_into_vram(lcd, vram::vChars2 + tiles_to_bytes(0x60), "Pokemon/gfx/font/font_extra.png");
				m_ctx.gfx.load_into_vram(lcd, vram::vFont, "Pokemon/gfx/font/font.png");

				// .noSaveFile: the text box, 4x13 tiles on the inside, and the 2 menu items
				screen_tile_map.draw_text_box_border(ScreenTileCoord(0, 0), 4, 13);
				screen_tile_map.draw_string(ScreenTileCoord(2, 2), "NEW GAME\nOPTION");
				screen_tile_map.transfer_bg_map();

				// Set up the menu for HandleMenuInput: the first item is selected, the cursor of the top item goes at (1, 2),
				// and the items are 0 to m_max_menu_item.
				// Without a save file that's 0 (NEW GAME) and 1 (OPTION)
				m_current_menu_item = 0;
				m_last_menu_item = 0;
				m_top_menu_item_x = 1;
				m_top_menu_item_y = 2;
				m_max_menu_item = m_save_file_status;

				start_accepting_input();
			});

		// Steps: HandleMenuInput, move the cursor until an item is confirmed.
		add_handle_menu_input(program);

		// Step: an item was confirmed, wait 20 frames
		program.add_delay_frames(20);
		// Step: act on the selected item
		program.add_instant([this, &program]()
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
					exit_to(program, GameState::OakIntro);
					return;
				}

				// DisplayOptionMenu, then draw the main menu again
				REX_WARN(LogStartMenu, "The option menu is not implemented yet");
				program.jump(g_main_menu_loop_label);
			});
	}

	void StartMenuState::end()
	{
		stop_accepting_input();
	}
	GameState StartMenuState::next_state() const
	{
		return m_next_state;
	}

	void StartMenuState::start_accepting_input()
	{
		rex::active_input_mappings::instance()->add("start_menu", m_input_mapping);
	}
	void StartMenuState::stop_accepting_input()
	{
		rex::active_input_mappings::instance()->remove(m_input_mapping);
	}

	void StartMenuState::add_handle_menu_input(FrameProgram& program)
	{
		// Step: put the cursor next to the selected item
		program.add_instant([this]() { place_menu_cursor(); });
		// .loop1: every time the cursor moves, the program comes back here
		program.add_label(g_handle_menu_input_loop_label);

		// Step, .loop2: check the input every frame, until an item is confirmed or the player returns to the title screen
		program.add([this, &program](s32)
			{
				if (m_ctx.input.is_pressed(*m_input_mapping, input_actions::g_return_to_title_screen))
				{
					stop_accepting_input();
					exit_to(program, GameState::TitleScreen);
					return StepResult::Done;
				}
				if (m_ctx.input.is_pressed(*m_input_mapping, input_actions::g_confirm))
				{
					stop_accepting_input();
					return StepResult::Done;
				}

				if (m_ctx.input.is_pressed(*m_input_mapping, input_actions::g_move_cursor_up) && m_current_menu_item > 0)
				{
					--m_current_menu_item;
				}
				else if (m_ctx.input.is_pressed(*m_input_mapping, input_actions::g_move_cursor_down) && m_current_menu_item < m_max_menu_item)
				{
					++m_current_menu_item;
				}

				if (m_current_menu_item != m_last_menu_item)
				{
					place_menu_cursor();
					// An action stays pressed for the whole frame, so wait for the next frame before checking the input again.
					// Otherwise a single press could move the cursor more than once
					program.jump(g_handle_menu_input_loop_label);
				}
				return StepResult::Continue;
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

	void StartMenuState::exit_to(FrameProgram& program, GameState nextState)
	{
		m_next_state = nextState;
		program.exit();
	}
}

#pragma once

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

namespace pokemon
{
	// The main menu shown after the title screen: NEW GAME and OPTION (CONTINUE once there are save files)
	// Port of MainMenu in engine/menus/main_menu.asm and HandleMenuInput in home/window.asm
	class StartMenuState : public StateTask
	{
	public:
		explicit StartMenuState(GameContext& ctx);

		void begin();
		GameState tick(s32 frameIdx);
		void end();

	private:
		void build_program();

		// Add HandleMenuInput to the program
		void add_handle_menu_input();
		// PlaceMenuCursor
		void place_menu_cursor();
		// Finish the menu and continue with another game state
		void exit_to(GameState nextState);

	private:
		GameContext& m_ctx;
		FrameProgram m_program;
		GameState m_next_state;

		u8 m_save_file_status;     // wSaveFileStatus: 1 = no save file, 2 = save file
		u8 m_current_menu_item;    // wCurrentMenuItem
		u8 m_last_menu_item;       // wLastMenuItem
		u8 m_max_menu_item;        // wMaxMenuItem
		u8 m_top_menu_item_x;      // wTopMenuItemX
		u8 m_top_menu_item_y;      // wTopMenuItemY
		u8 m_menu_watched_keys;    // wMenuWatchedKeys
		rex::TileID m_tile_behind_cursor; // wTileBehindCursor
		u8 m_menu_input_result;    // the buttons that made HandleMenuInput return
	};
}

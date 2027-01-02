#pragma once

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

#include "rex_engine/assets/input_mapping.h"

namespace pokemon
{
	// The main menu shown after the title screen: NEW GAME and OPTION (CONTINUE once there are save files)
	// Port of MainMenu in engine/menus/main_menu.asm and HandleMenuInput in home/window.asm
	class StartMenuState : public StateTask
	{
	public:
		explicit StartMenuState(GameContext& ctx);
		~StartMenuState() override;

		void build_program(FrameProgram& program) override;
		void end() override;
		GameState next_state() const override;

	private:
		void start_accepting_input();
		void stop_accepting_input();

		// Add HandleMenuInput to the program
		void add_handle_menu_input(FrameProgram& program);
		// PlaceMenuCursor
		void place_menu_cursor();
		// Finish the program and continue with another game state
		void exit_to(FrameProgram& program, GameState nextState);

	private:
		GameContext& m_ctx;
		GameState m_next_state; // Depends on what the user picks, see exit_to

		rex::InputMapping* m_input_mapping;

		u8 m_save_file_status;     // wSaveFileStatus: 1 = no save file, 2 = save file
		u8 m_current_menu_item;    // wCurrentMenuItem
		u8 m_last_menu_item;       // wLastMenuItem
		u8 m_max_menu_item;        // wMaxMenuItem
		u8 m_top_menu_item_x;      // wTopMenuItemX
		u8 m_top_menu_item_y;      // wTopMenuItemY
		rex::TileID m_tile_behind_cursor; // wTileBehindCursor
	};
}

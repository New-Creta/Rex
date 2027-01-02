#pragma once

#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/engine/engine.h"
#include "rex_engine/engine/types.h"
#include "rex_engine/frameinfo/frameinfo.h"
#include "rex_engine/string/stringid.h"

namespace pokemon
{
	// The names of all actions in the input mappings of the game.
	// Use these to query or bind an action, instead of creating an id from a string literal.
	// They have to match the names in the json files
	namespace input_actions
	{
		// Pokemon/inputs/intro.json
		inline constexpr rex::StringID g_skip = "skip"_sid;

		// Pokemon/inputs/start_menu.json
		inline constexpr rex::StringID g_move_cursor_up = "move_cursor_up"_sid;
		inline constexpr rex::StringID g_move_cursor_down = "move_cursor_down"_sid;
		inline constexpr rex::StringID g_confirm = "confirm"_sid;
		inline constexpr rex::StringID g_return_to_title_screen = "return_to_title_screen"_sid;

		// Pokemon/inputs/player_input.json
		inline constexpr rex::StringID g_walk_up = "walk_up"_sid;
		inline constexpr rex::StringID g_walk_down = "walk_down"_sid;
		inline constexpr rex::StringID g_walk_left = "walk_left"_sid;
		inline constexpr rex::StringID g_walk_right = "walk_right"_sid;
		inline constexpr rex::StringID g_idle_up = "idle_up"_sid;
		inline constexpr rex::StringID g_idle_down = "idle_down"_sid;
		inline constexpr rex::StringID g_idle_left = "idle_left"_sid;
		inline constexpr rex::StringID g_idle_right = "idle_right"_sid;
	}

	// Queries the actions of an input mapping for the game, which doesn't run a frame every engine frame.
	// Input that comes in while the game isn't running is seen the next time it runs.
	//
	// Use this to check if an action is pressed or released, instead of asking the input mapping directly.
	// By default, the mapping only looks at the current engine frame, so the game would miss input.
	// Checking if an action is held can be done with InputMapping::is_down, that doesn't depend on a frame
	class GameInput
	{
	public:
		// Returns if the action went down since the last game frame.
		// This stays true for the entire game frame
		bool is_pressed(const rex::InputMapping& mapping, const rex::StringID& action) const
		{
			return mapping.is_pressed(action, m_last_run_engine_frame);
		}
		// Returns if the action is held down
		bool is_down(const rex::InputMapping& mapping, const rex::StringID& action) const
		{
			return mapping.is_down(action);
		}
		// Returns if the action went up since the last game frame
		bool is_released(const rex::InputMapping& mapping, const rex::StringID& action) const
		{
			return mapping.is_released(action, m_last_run_engine_frame);
		}

		// Called by the game session after it has run a game frame
		void end_frame()
		{
			m_last_run_engine_frame = rex::engine::instance()->frame_info().index();
		}

	private:
		// The engine frame in which the last game frame ran, -1 if none did yet
		card32 m_last_run_engine_frame = -1;
	};
}

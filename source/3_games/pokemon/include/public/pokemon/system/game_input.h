#pragma once

#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/engine/engine.h"
#include "rex_engine/engine/types.h"
#include "rex_engine/frameinfo/frameinfo.h"

#include "rex_std/string_view.h"

namespace pokemon
{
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
		bool is_pressed(const rex::InputMapping& mapping, rsl::string_view action) const
		{
			return mapping.is_pressed(action, m_last_run_engine_frame);
		}
		// Returns if the action is held down
		bool is_down(const rex::InputMapping& mapping, rsl::string_view action) const
		{
			return mapping.is_down(action);
		}
		// Returns if the action went up since the last game frame
		bool is_released(const rex::InputMapping& mapping, rsl::string_view action) const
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

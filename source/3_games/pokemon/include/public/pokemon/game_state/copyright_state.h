#pragma once

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

namespace pokemon
{
	// The copyright screen, the start of PlayShootingStar in engine/movie/intro.asm
	class CopyrightState : public StateTask
	{
	public:
		explicit CopyrightState(GameContext& ctx);

		void begin();
		GameState tick(s32 frameIdx);
		void end();

	private:
		// LoadCopyrightTiles
		void load_copyright_tiles();

	private:
		GameContext& m_ctx;
	};
}

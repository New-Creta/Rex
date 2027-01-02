#pragma once

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

namespace pokemon
{
	// Draws the black bars and loads the intro graphics, part of PlayShootingStar in engine/movie/intro.asm
	class BlackBordersState : public StateTask
	{
	public:
		explicit BlackBordersState(GameContext& ctx);

		void build_program(FrameProgram& program) override;
		GameState next_state() const override;

	private:
		// IntroDrawBlackBars
		void intro_draw_black_bars();
		// LoadIntroGraphics
		void load_intro_graphics();

	private:
		GameContext& m_ctx;
	};
}

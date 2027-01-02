#pragma once

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

namespace pokemon
{
	// The shooting star going over the Game Freak logo, the logo flashing and the small stars falling down.
	// AnimateShootingStar and the end of PlayShootingStar in engine/movie/intro.asm and engine/movie/splash.asm
	class GamefreakLogoState : public StateTask
	{
	public:
		explicit GamefreakLogoState(GameContext& ctx);
		~GamefreakLogoState() override;

		void build_program(FrameProgram& program) override;
		void begin() override;
		void end() override;
		GameState next_state() const override;

	private:
		void start_accepting_input();
		void stop_accepting_input();

		// LoadShootingStarGraphics
		void load_shooting_star_graphics();
		// MoveDownSmallStars: one iteration
		void move_down_small_stars();

	private:
		GameContext& m_ctx;
		rex::InputMapping* m_input_mapping;

		u8 m_move_down_small_stars_oam_count; // wMoveDownSmallStarsOAMCount
	};
}

#include "pokemon/game_state/battle_state.h"

namespace pokemon
{
	void BattleState::build_program(FrameProgram& program)
	{
		// Battles aren't ported yet, stay in this state forever
		program.add([](s32) { return StepResult::Continue; });
	}
	GameState BattleState::next_state() const
	{
		return GameState::Overworld;
	}
}
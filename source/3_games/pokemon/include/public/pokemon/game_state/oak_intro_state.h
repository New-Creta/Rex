#pragma once

#include "pokemon/state_task.h"

namespace pokemon
{
	class OakIntroState : public StateTask
	{
	public:
		void build_program(FrameProgram& program) override;
		GameState next_state() const override;
	};
}
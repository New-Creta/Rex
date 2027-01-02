#pragma once

#include "pokemon/frame_program.h"
#include "pokemon/game_state/game_state.h"

namespace pokemon
{
	// A scene of the game. It builds the program (the logic that should be executed)
	// This program is then run by the game session
	class StateTask
	{
	public:
		// The states are owned and destroyed through a pointer to this class
		virtual ~StateTask() = default;

		// Add the steps that run every frame while the state is active.
		// The program is empty when it's passed in and outlives the state, so steps can hold on to a reference to it
		virtual void build_program(FrameProgram& program) = 0;
		// Executed straight away when the state becomes active, eg. to load what the state needs
		virtual void begin() {}
		// Executed straight away when the program is finished
		virtual void end() {}

		// The state to continue with, only called once the program is finished
		virtual GameState next_state() const = 0;
	};
}
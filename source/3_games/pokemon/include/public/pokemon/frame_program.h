#pragma once

#include "rex_engine/engine/types.h"

#include "rex_std/functional.h"
#include "rex_std/string.h"
#include "rex_std/string_view.h"
#include "rex_std/unordered_map.h"
#include "rex_std/vector.h"

namespace pokemon
{
	enum class StepResult
	{
		Done, // The step is done, move on to the next step in the same frame
		Continue, // The step isn't done yet, it continues next frame by getting called again
	};

	// The original game is written as straight-line code that waits for frames (DelayFrames, CheckForUserInterruption, ...)
	// and jumps around with labels. A FrameProgram lets a game state write the same code, step by step, without blocking the engine.
	//
	// Every frame, steps are executed in order until a step returns Continue.
	// Each step gets the number of frames it has been waiting for, which is 0 the first time it's called.
	// Steps can jump to a label, like a "jp" in the original code.
	//
	// There's a single program, owned by the game session. It's cleared and built again by every game state that becomes active,
	// so only the steps of the active state take up memory.
	class FrameProgram
	{
	public:
		using StepFunc = rsl::function<StepResult(s32 numFramesWaited)>;

		// Add a step to the end of the program
		void add(StepFunc step);
		// Add an instant step, which never waits
		void add_instant(rsl::function<void()> func);
		// Add a label at the current end of the program, so steps can jump to it
		void add_label(rsl::string_view name);

		// DelayFrames: wait a number of frames
		void add_delay_frames(s32 numFrames);

		// Jump to a label. Only valid to call from within a step.
		// When the step returns, the program goes on from the label
		void jump(rsl::string_view label);
		// Finish the program, skipping all steps that are left. Only valid to call from within a step.
		void exit();

		// Run the program for a single frame
		void run_frame();

		// Returns true once the last step has finished
		bool is_finished() const;

		// Remove all steps and labels, releasing their memory.
		// Not valid to call from within a step, as it'd destroy the step that's running
		void clear();

	private:
		struct Step
		{
			StepFunc func;
			s32 num_frames_waited;
		};

		rsl::vector<Step> m_steps;
		rsl::unordered_map<rsl::string, s32> m_labels;
		s32 m_step_counter = 0;
		s32 m_jump_target = -1;
	};
}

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
		Next, // The step is done, continue with the next step in the same frame
		Wait, // The step isn't done yet, call it again next frame
	};

	// The original game is written as straight-line code that waits for frames (DelayFrames, CheckForUserInterruption, ...)
	// and jumps around with labels. A FrameProgram lets a game state write the same code, step by step, without blocking the engine.
	//
	// Every frame, steps are executed in order until a step returns Wait.
	// Each step gets the number of frames it has been waiting for, which is 0 the first time it's called.
	// Steps can jump to a label, like a "jp" in the original code.
	//
	// A game state builds its program when it begins and clears it when it ends,
	// so only the program of the active state takes up memory.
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
		// When the step returns, execution continues from the label
		void jump(rsl::string_view label);

		// Run the program for a single frame
		void run_frame();

		// Returns true once the last step has finished
		bool is_finished() const;

		// Remove all steps and labels, releasing their memory
		void clear();

	private:
		struct Step
		{
			StepFunc func;
			s32 num_frames_waited;
		};

		rsl::vector<Step> m_steps;
		rsl::unordered_map<rsl::string, s32> m_labels;
		s32 m_pc = 0;
		s32 m_jump_target = -1;
	};
}

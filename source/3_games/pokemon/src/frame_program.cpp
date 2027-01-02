#include "pokemon/frame_program.h"

#include "rex_engine/diagnostics/assert.h"

namespace pokemon
{
	namespace
	{
		// Steps that never wait and keep jumping back would hang the game.
		// No frame of the original game comes close to this many steps.
		constexpr s32 g_max_steps_per_frame = 10000;
	}

	void FrameProgram::add(StepFunc step)
	{
		m_steps.push_back(Step{ rsl::move(step), 0 });
	}

	void FrameProgram::add_instant(rsl::function<void()> func)
	{
		add([func = rsl::move(func)](s32) { func(); return StepResult::Done; });
	}

	void FrameProgram::add_label(rsl::string_view name)
	{
		REX_ASSERT_X(!m_labels.contains(rsl::string(name)), "Label {} is defined twice", name);
		m_labels.emplace(rsl::string(name), m_steps.size());
	}

	void FrameProgram::add_delay_frames(s32 numFrames)
	{
		add([numFrames](s32 numFramesWaited) { return numFramesWaited < numFrames ? StepResult::Continue : StepResult::Done; });
	}

	void FrameProgram::jump(rsl::string_view label)
	{
		auto it = m_labels.find(rsl::string(label));
		REX_ASSERT_X(it != m_labels.end(), "Unknown label {}", label);
		m_jump_target = it->value;
	}

	void FrameProgram::exit()
	{
		m_jump_target = m_steps.size();
	}

	void FrameProgram::run_frame()
	{
		s32 num_steps_executed = 0;
		while (m_step_counter < m_steps.size())
		{
			REX_ASSERT_X(++num_steps_executed < g_max_steps_per_frame, "Frame program is stuck in a loop that never waits for a frame");

			Step& step = m_steps[m_step_counter];
			m_jump_target = -1;
			StepResult result = step.func(step.num_frames_waited);

			if (m_jump_target != -1)
			{
				step.num_frames_waited = 0;
				m_step_counter = m_jump_target;
				m_jump_target = -1;
				if (result == StepResult::Continue)
				{
					return;
				}
				continue;
			}

			if (result == StepResult::Continue)
			{
				++step.num_frames_waited;
				return;
			}

			step.num_frames_waited = 0;
			++m_step_counter;
		}
	}

	bool FrameProgram::is_finished() const
	{
		return m_step_counter >= m_steps.size();
	}

	void FrameProgram::clear()
	{
		// Swap with empty containers so the memory actually gets released
		rsl::vector<Step>().swap(m_steps);
		rsl::unordered_map<rsl::string, s32>().swap(m_labels);
		m_step_counter = 0;
		m_jump_target = -1;
	}
}

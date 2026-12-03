#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/engine/engine.h"
#include "rex_engine/frameinfo/frameinfo.h"

#include "rex_std/algorithm.h"

namespace pokemon
{
	// The Game Boy's CPU runs at 4194304 Hz and it takes 70224 cycles to draw a single frame
	constexpr f32 g_gameboy_frames_per_second = 4194304.0f / 70224.0f; // ~59.73

	// Converts the engine's frame time into Game Boy frames
	// so game logic runs at the original's speed, regardless of the refresh rate of the display
	class FrameClock
	{
	public:
		// Accumulate the time that passed since the last update and return how many Game Boy frames need to run
		s32 advance()
		{
			const f32 num_new_frames = rex::engine::instance()->frame_info().delta_time().to_seconds() * g_gameboy_frames_per_second;
			m_num_pending_frames += rsl::min(num_new_frames, s_max_frames_per_update);

			const s32 num_frames = static_cast<s32>(m_num_pending_frames);
			m_num_pending_frames -= static_cast<f32>(num_frames);
			return num_frames;
		}

	private:
		// The original game never skips a frame, if we hitch (eg. while loading), don't jump ahead
		static constexpr f32 s_max_frames_per_update = 4.0f;

		// Game Boy frames that still need to run, based on the time that passed
		f32 m_num_pending_frames = 0.0f;
	};
}

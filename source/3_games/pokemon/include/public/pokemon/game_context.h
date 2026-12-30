#pragma once

#include "pokemon/frame_program.h"
#include "pokemon/system/gfx_library.h"
#include "pokemon/system/joypad.h"
#include "pokemon/system/palette_commands.h"
#include "pokemon/system/screen_tile_map.h"

#include "rex_engine/gfx/rendering/lcd.h"

#include "rex_std/string.h"

namespace pokemon
{
	// The systems every game state talks to.
	// They're owned by the game session and live for the entire game
	struct GameContext
	{
		// What's drawn: video memory, sprites and registers
		rex::gfx::Lcd& lcd;
		// The tile map screens are built in, before it's copied to the LCD
		ScreenTileMap& screen_tile_map;
		Joypad& joypad;
		const GfxLibrary& gfx;
		PaletteCommands& palettes;
	};

	// Poll the joypad and return true if the user wants to skip ahead
	// See CheckForUserInterruption in home/overworld.asm: Up+Select+B, Start or A
	inline bool poll_user_interruption(Joypad& joypad)
	{
		joypad.poll();

		const u8 skip_combo = D_UP | SELECT | B_BUTTON;
		return joypad.held() == skip_combo || (joypad.pressed() & (START | A_BUTTON)) != 0;
	}

	// CheckForUserInterruption: wait a number of frames, jumping to a label if the user interrupts
	inline void add_check_for_user_interruption(FrameProgram& program, Joypad& joypad, s32 numFrames, rsl::string_view interruptedLabel)
	{
		program.add([&program, &joypad, numFrames, label = rsl::string(interruptedLabel)](s32 numFramesWaited)
			{
				if (numFramesWaited == 0)
				{
					return StepResult::Wait;
				}

				if (poll_user_interruption(joypad))
				{
					program.jump(label);
					return StepResult::Next;
				}

				return numFramesWaited >= numFrames ? StepResult::Next : StepResult::Wait;
			});
	}

	// Delay3: in the original game the bg map is updated in thirds, so it waits 3 frames to let it fully update.
	inline void add_delay3(FrameProgram& program)
	{
		program.add_delay_frames(3);
	}
}

#pragma once

#include "pokemon/frame_program.h"
#include "pokemon/system/game_input.h"
#include "pokemon/system/gfx_library.h"
#include "pokemon/system/palette_manager.h"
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
		// Queries the actions of an input mapping
		const GameInput& input;
		const GfxLibrary& gfx;
		// The colours on the screen: palette registers and Super Game Boy colours
		PaletteManager& palettes;
	};

	// Returns true if the user wants to skip ahead. The mapping needs to have a "skip" action, see inputs/intro.json
	// See CheckForUserInterruption in home/overworld.asm: Up+Select+B, Start or A
	inline bool is_interrupted_by_user(const GameInput& input, const rex::InputMapping& mapping)
	{
		return input.is_pressed(mapping, input_actions::g_skip);
	}

	// CheckForUserInterruption: wait a number of frames, jumping to a label if the user interrupts
	inline void add_check_for_user_interruption(FrameProgram& program, const GameInput& input, const rex::InputMapping& mapping, s32 numFrames, rsl::string_view interruptedLabel)
	{
		program.add([&program, &input, &mapping, numFrames, label = rsl::string(interruptedLabel)](s32 numFramesWaited)
			{
				if (numFramesWaited == 0)
				{
					return StepResult::Continue;
				}

				if (is_interrupted_by_user(input, mapping))
				{
					program.jump(label);
					return StepResult::Done;
				}

				return numFramesWaited >= numFrames ? StepResult::Done : StepResult::Continue;
			});
	}
}

#include "pokemon/game_state/oak_intro_state.h"

#include "rex_engine/engine/defines.h"

namespace pokemon
{
	void OakIntroState::build_program(FrameProgram& /*program*/)
	{
		// No steps, so the program is finished straight away
		REX_STATIC_TODO("Port OakSpeech (engine/movie/oak_speech/oak_speech.asm), for now a new game starts in the overworld straight away");
	}
	GameState OakIntroState::next_state() const
	{
		return GameState::Overworld;
	}
}
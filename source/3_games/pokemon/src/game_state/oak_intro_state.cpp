#include "pokemon/game_state/oak_intro_state.h"

#include "rex_engine/engine/defines.h"

namespace pokemon
{
	OakIntroState::OakIntroState()
		: StateTask(
			[this]() { begin(); },
			[this](s32 frameIdx) { return tick(frameIdx); },
			[this]() { end(); }
		)
	{

	}

	void OakIntroState::begin()
	{

	}
	GameState OakIntroState::tick(s32 /*frameIdx*/)
	{
		REX_STATIC_TODO("Port OakSpeech (engine/movie/oak_speech/oak_speech.asm), for now a new game starts in the overworld straight away");
		return GameState::Overworld;
	}
	void OakIntroState::end()
	{

	}
}
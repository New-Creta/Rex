#pragma once

#include "rex_engine/engine/types.h"

namespace pokemon
{
	class SuperGameBoy;

	// SET_PAL_* constants, constants/palette_constants.asm
	// Every command colours the screen for a scene of the game
	enum class SetPal : u8
	{
		BattleBlack,
		Battle,
		TownMap,
		StatusScreen,
		Pokedex,
		Slots,
		TitleScreen,
		NidorinoIntro,
		Generic,
		Overworld,
		PartyMenu,
		PokemonWholeScreen,
		GameFreakIntro,
		TrainerCard,

		PartyMenuHpBars = 0xFC,
		Default = 0xFF,
	};

	// The palette commands of engine/gfx/palettes.asm.
	// A command sends 2 packets to the Super Game Boy (SendSGBPackets):
	// 1) PAL_SET: pick the 4 palettes used by the scene
	// 2) ATTR_BLK: pick which of those 4 palettes every part of the screen uses
	class PaletteCommands
	{
	public:
		explicit PaletteCommands(SuperGameBoy& sgb);

		// RunPaletteCommand
		void run(SetPal command);
		// RunDefaultPaletteCommand: run the command a scene set as the default to return to (wDefaultPaletteCommand)
		void run_default();

	private:
		SuperGameBoy& m_sgb;

		// wDefaultPaletteCommand
		SetPal m_default_palette_command;
	};
}

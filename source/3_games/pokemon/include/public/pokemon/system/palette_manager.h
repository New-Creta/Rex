#pragma once

#include "pokemon/constants/render_constants.h"

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/rendering/lcd.h"
#include "rex_engine/gfx/rendering/palettes.h"

#include "rex_std/optional.h"

namespace pokemon
{
	// The scenes that have their own Super Game Boy colours.
	// Order matches the SET_PAL_* constants in constants/palette_constants.asm
	enum class PaletteScene : u8
	{
		BattleBlack,
		Battle,
		TownMap,
		StatusScreen,
		Pokedex,
		Slots,
		TitleScreen,
		NidorinoIntro,
		Generic, // used mostly for menus and the Oak intro
		Overworld,
		PartyMenu,
		PokemonWholeScreen,
		GameFreakIntro,
		TrainerCard
	};

	// The 3 palette registers, see rex::gfx::PaletteRegister
	struct PaletteRegisters
	{
		rex::gfx::PaletteRegister bg;   // rBGP, used by the background and window
		rex::gfx::PaletteRegister obj0; // rOBP0, used by sprites using sprite palette 0
		rex::gfx::PaletteRegister obj1; // rOBP1, used by sprites using sprite palette 1
	};

	// Every colour index gets the shade with the same number, 0b11100100 in the original
	constexpr rex::gfx::PaletteRegister g_identity_shades = rex::gfx::PaletteRegister::from_shades(
		constants::g_shade_black, 
		constants::g_shade_dark, 
		constants::g_shade_light, 
		constants::g_shade_white
	);

	// Everything that decides the colours on the screen goes through here. There are 2 parts to it:
	//
	// - Shades: the palette registers turn the colour indices of tiles into shades (0-3).
	//   The game changes these to fade, flash and blink.
	// - Colours: what those shades look like.
	//   Without a Super Game Boy, that's fixed: it's how the Game Boy's LCD shows them.
	//   With a Super Game Boy, every scene picks 4 colour palettes and which parts of the screen use which of them.
	//
	// The 2 are independent, changing one never changes the other.
	// Scenes can be set whether the Super Game Boy is enabled or not, so game states don't need to check for it.
	//
	// The registers are stored in the LCD, as that's what gets drawn. Don't change them through Lcd::set_registers, use this class instead.
	// When changing other LCD registers, don't call this class in between Lcd::registers and Lcd::set_registers, its changes would get overwritten
	class PaletteManager
	{
	public:
		// Starts with the Super Game Boy disabled and without a scene
		explicit PaletteManager(rex::gfx::Lcd& lcd);

		// ---------------------------------
		// Colours
		// ---------------------------------
		// Use the Super Game Boy colours of the current scene. Until there is a scene, the colours of the Game Boy's LCD are used
		void enable_sgb();
		// Use the colours of the Game Boy's LCD
		void disable_sgb();
		bool is_sgb_enabled() const;

		// RunPaletteCommand, home/palettes.asm: use the colours of a scene
		void set_scene(PaletteScene scene);
		// RunDefaultPaletteCommand, home/palettes.asm: go back to the default scene
		void use_default_scene();

		// ---------------------------------
		// Shades
		// ---------------------------------
		PaletteRegisters registers() const;
		void set_registers(const PaletteRegisters& registers);
		void set_bg(rex::gfx::PaletteRegister palette);
		void set_obj0(rex::gfx::PaletteRegister palette);
		void set_obj1(rex::gfx::PaletteRegister palette);

		// GBPalNormal, home/palettes.asm: the shades most screens are drawn with. Leaves the second sprite palette as it is
		void use_normal();
		// LoadGBPal, home/fade.asm: the shades used when nothing is faded or darkened.
		// The same as use_normal, but this sets the second sprite palette as well
		void use_default();
		// GBPalWhiteOut, home/palettes.asm: turn every shade white, which hides everything on the screen
		void use_white_out();

	private:
		// Apply the colours that should be visible right now, based on the scene and if the Super Game Boy is enabled
		void apply_colors();

	private:
		rex::gfx::Lcd& m_lcd;

		// What the 4 shades look like on the Game Boy's LCD, without a Super Game Boy
		rex::gfx::ScreenPalettes m_lcd_colors;

		// The scene that was set last, if any. Kept while the Super Game Boy is disabled, so it can be enabled at any time
		rsl::optional<PaletteScene> m_scene;
		// wDefaultPaletteCommand: the scene to go back to after something temporarily changed the colours, eg. a menu.
		// The original sets this to the generic scene in SetPal_GameFreakIntro, the first scene after boot. Here it just starts out that way.
		// The overworld and battle scenes make themselves the default, that has to be added once they're supported
		PaletteScene m_default_scene;
	};
}

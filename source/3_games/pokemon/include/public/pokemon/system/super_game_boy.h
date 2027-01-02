#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/rendering/lcd.h"
#include "rex_engine/gfx/rendering/palettes.h"

namespace pokemon
{
	// The colour palettes the game sends to the Super Game Boy when it boots (SuperPalettes, data/sgb/sgb_palettes.asm)
	// Names and order match the PAL_* constants in constants/palette_constants.asm
	enum class SgbPalette : u8
	{
		Route,
		Pallet,
		Viridian,
		Pewter,
		Cerulean,
		Lavender,
		Vermilion,
		Celadon,
		Fuchsia,
		Cinnabar,
		Indigo,
		Saffron,
		TownMap,
		Logo1,
		Logo2,
		Pal0F,
		MewMon,
		BlueMon,
		RedMon,
		CyanMon,
		PurpleMon,
		BrownMon,
		GreenMon,
		PinkMon,
		YellowMon,
		GreyMon,
		Slots1,
		Slots2,
		Slots3,
		Slots4,
		Black,
		GreenBar,
		YellowBar,
		RedBar,
		Badge,
		Cave,
		GameFreak,

		Count
	};

	// PAL_SET packet: the 4 palettes the attribute map can pick from
	struct PalPacket
	{
		rsl::array<SgbPalette, rex::gfx::sgb::g_num_palettes> palettes;
	};

	// ATTR_BLK control code: which 8x8 pixel areas of the screen a data set changes
	namespace attr_blk
	{
		constexpr u8 g_inside = 1 << 0;  // the areas inside of the rectangle
		constexpr u8 g_border = 1 << 1;  // the areas on the edge of the rectangle
		constexpr u8 g_outside = 1 << 2; // the areas outside of the rectangle
	}

	// ATTR_BLK_DATA: a rectangle of 8x8 pixel areas and the palettes it gives the areas inside of it, on its edge and outside of it
	// Coordinates are in 8x8 pixel areas and inclusive
	struct AttrBlkData
	{
		u8 control;          // which areas get changed, see attr_blk
		u8 inside_palette;   // 0-3
		u8 border_palette;   // 0-3
		u8 outside_palette;  // 0-3
		u8 x1;
		u8 y1;
		u8 x2;
		u8 y2;
	};

	// ATTR_BLK packet: data sets that get applied in order, later data sets overwrite earlier ones
	struct BlkPacket
	{
		const AttrBlkData* data_sets;
		s32 num_data_sets;
	};

	template <s32 NumDataSets>
	constexpr BlkPacket blk_packet(const AttrBlkData (&dataSets)[NumDataSets])
	{
		return BlkPacket{ dataSets, NumDataSets };
	}

	// The Super Game Boy colours the picture the Game Boy's LCD outputs.
	// It has 4 active colour palettes and an attribute map with a palette for every 8x8 pixel area of the screen, 20x18 in total.
	// The game talks to it by sending packets, only the packets that change the colours are emulated:
	// - PAL_SET: pick the 4 active palettes from the palettes the game sent when it booted
	// - ATTR_BLK: pick the palette of rectangles of 8x8 pixel areas
	// Packets take effect straight away, the time it takes the original game to send them isn't emulated.
	class SuperGameBoy
	{
	public:
		explicit SuperGameBoy(rex::gfx::Lcd& lcd);

		// LoadSGB: the game checks if it runs on a Super Game Boy and sends it the palettes.
		// This port always runs on a Super Game Boy
		void load();

		bool is_enabled() const;

		// PAL_SET
		void pal_set(const PalPacket& packet);
		// ATTR_BLK
		void attr_blk(const BlkPacket& packet);

	private:
		rex::gfx::Lcd& m_lcd;

		// The colours of the 4 active palettes, as they're uploaded to the renderer
		rex::gfx::ScreenPalettes m_palettes;
	};
}

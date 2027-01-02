#include "pokemon/system/palette_commands.h"

#include "pokemon/system/super_game_boy.h"

#include "rex_engine/diagnostics/log.h"

namespace pokemon
{
	DEFINE_LOG_CATEGORY(LogPaletteCommands);

	namespace
	{
		// ---------------------------------
		// ATTR_BLK packets, data/sgb/sgb_packets.asm
		// { control, inside, border, outside, x1, y1, x2, y2 }
		// ---------------------------------
		constexpr AttrBlkData g_blk_packet_whole_screen[] =
		{
			{ 0b011, 0, 0, 0,  0,  0, 19, 17 },
		};

		constexpr AttrBlkData g_blk_packet_battle[] =
		{
			{ 0b111, 2, 2, 0,  0, 12, 19, 17 }, // message box: pal 2
			{ 0b011, 1, 1, 0,  1,  0, 10,  3 }, // enemy HP bar: pal 1
			{ 0b011, 0, 0, 0, 10,  7, 19, 10 }, // player HP bar: pal 0
			{ 0b011, 2, 2, 0,  0,  4,  8, 11 }, // player mon: pal 2
			{ 0b011, 3, 3, 0, 11,  0, 19,  6 }, // enemy mon : pal 3
		};

		constexpr AttrBlkData g_blk_packet_slots[] =
		{
			{ 0b011, 1, 1, 0,  0,  0, 19, 11 }, // "3" rows and top of screen: pal 1
			{ 0b011, 2, 2, 0,  0,  4, 19,  9 }, // "2" rows: pal 2
			{ 0b010, 3, 3, 0,  0,  6, 19,  7 }, // "1" row: pal 3
			{ 0b011, 0, 0, 0,  4,  4, 15,  9 }, // slot reels: pal 0
			{ 0b011, 0, 0, 0,  0, 12, 19, 17 }, // message box: pal 0
		};

		constexpr AttrBlkData g_blk_packet_title_screen[] =
		{
			{ 0b011, 0, 0, 0,  0,  0, 19,  7 }, // pokemon logo: pal 0
			{ 0b010, 1, 1, 0,  0,  8, 19,  9 }, // version text: pal 1
			{ 0b011, 2, 2, 0,  0, 10, 19, 17 }, // player, mon, copyright text: pal 2
		};

		constexpr AttrBlkData g_blk_packet_nidorino_intro[] =
		{
			{ 0b011, 1, 1, 0,  0,  0, 19,  3 }, // upper black bar: pal 1
			{ 0b011, 0, 0, 0,  0,  4, 19, 13 }, // letterbox: pal 0
			{ 0b011, 1, 1, 0,  0, 14, 19, 17 }, // lower black bar: pal 1
		};

		constexpr AttrBlkData g_blk_packet_game_freak_intro[] =
		{
			{ 0b111, 1, 1, 0,  5, 11,  7, 13 }, // falling stars (left): pal 1, GameFreak logo: pal 0
			{ 0b010, 2, 2, 0,  8, 11,  9, 13 }, // falling stars (middle): pal 2
			{ 0b011, 3, 3, 0, 12, 11, 14, 13 }, // falling stars (right): pal 3
		};

		// ---------------------------------
		// PAL_SET packets, data/sgb/sgb_packets.asm
		// A palette of 0 in the original is PAL_ROUTE
		// ---------------------------------
		constexpr PalPacket g_pal_packet_black            = { { SgbPalette::Black, SgbPalette::Black, SgbPalette::Black, SgbPalette::Black } };
		constexpr PalPacket g_pal_packet_town_map         = { { SgbPalette::TownMap, SgbPalette::Route, SgbPalette::Route, SgbPalette::Route } };
		constexpr PalPacket g_pal_packet_slots            = { { SgbPalette::Slots1, SgbPalette::Slots2, SgbPalette::Slots3, SgbPalette::Slots4 } };
		constexpr PalPacket g_pal_packet_title_screen     = { { SgbPalette::Logo2, SgbPalette::Logo1, SgbPalette::MewMon, SgbPalette::PurpleMon } };
		constexpr PalPacket g_pal_packet_generic          = { { SgbPalette::MewMon, SgbPalette::Route, SgbPalette::Route, SgbPalette::Route } };
		constexpr PalPacket g_pal_packet_nidorino_intro   = { { SgbPalette::PurpleMon, SgbPalette::Black, SgbPalette::Route, SgbPalette::Route } };
		constexpr PalPacket g_pal_packet_game_freak_intro = { { SgbPalette::GameFreak, SgbPalette::RedMon, SgbPalette::Viridian, SgbPalette::BlueMon } };
	}

	PaletteCommands::PaletteCommands(SuperGameBoy& sgb)
		: m_sgb(&sgb)
		, m_default_palette_command(SetPal::BattleBlack) // WRAM starts out cleared
	{}

	void PaletteCommands::run(SetPal command)
	{
		// RunPaletteCommand only runs on a Super Game Boy, this port always runs on one

		// _RunPaletteCommand
		if (command == SetPal::Default)
		{
			command = m_default_palette_command;
		}

		// SetPalFunctions: every function picks the 2 packets to send
		PalPacket pal_packet{};
		BlkPacket blk_packet_to_send{};
		switch (command)
		{
		case SetPal::BattleBlack:
			pal_packet = g_pal_packet_black;
			blk_packet_to_send = blk_packet(g_blk_packet_battle);
			break;
		case SetPal::TownMap:
			pal_packet = g_pal_packet_town_map;
			blk_packet_to_send = blk_packet(g_blk_packet_whole_screen);
			break;
		case SetPal::Slots:
			pal_packet = g_pal_packet_slots;
			blk_packet_to_send = blk_packet(g_blk_packet_slots);
			break;
		case SetPal::TitleScreen:
			pal_packet = g_pal_packet_title_screen;
			blk_packet_to_send = blk_packet(g_blk_packet_title_screen);
			break;
		case SetPal::NidorinoIntro:
			pal_packet = g_pal_packet_nidorino_intro;
			blk_packet_to_send = blk_packet(g_blk_packet_nidorino_intro);
			break;
		case SetPal::Generic:
			// used mostly for menus and the Oak intro
			pal_packet = g_pal_packet_generic;
			blk_packet_to_send = blk_packet(g_blk_packet_whole_screen);
			break;
		case SetPal::GameFreakIntro:
			pal_packet = g_pal_packet_game_freak_intro;
			blk_packet_to_send = blk_packet(g_blk_packet_game_freak_intro);
			m_default_palette_command = SetPal::Generic;
			break;

		// These commands build their packets from the game's state, which this port doesn't have yet
		case SetPal::Battle:
			REX_WARN(LogPaletteCommands, "SET_PAL_BATTLE is not supported yet, it needs the battle mons and their HP bar colours");
			return;
		case SetPal::StatusScreen:
			REX_WARN(LogPaletteCommands, "SET_PAL_STATUS_SCREEN is not supported yet, it needs the status screen's mon and HP bar colour");
			return;
		case SetPal::Pokedex:
			REX_WARN(LogPaletteCommands, "SET_PAL_POKEDEX is not supported yet, it needs the pokedex entry's mon");
			return;
		case SetPal::Overworld:
			REX_WARN(LogPaletteCommands, "SET_PAL_OVERWORLD is not supported yet, it needs the current map and tileset");
			return;
		case SetPal::PartyMenu:
		case SetPal::PartyMenuHpBars:
			REX_WARN(LogPaletteCommands, "SET_PAL_PARTY_MENU is not supported yet, it needs the party's HP bar colours");
			return;
		case SetPal::PokemonWholeScreen:
			REX_WARN(LogPaletteCommands, "SET_PAL_POKEMON_WHOLE_SCREEN is not supported yet, it needs the mon on screen");
			return;
		case SetPal::TrainerCard:
			REX_WARN(LogPaletteCommands, "SET_PAL_TRAINER_CARD is not supported yet, it needs the obtained badges");
			return;
		case SetPal::Default:
			// Already replaced by the default command above
			return;
		}

		// SendSGBPackets
		m_sgb->pal_set(pal_packet);
		m_sgb->attr_blk(blk_packet_to_send);
	}

	void PaletteCommands::run_default()
	{
		run(SetPal::Default);
	}
}

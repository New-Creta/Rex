#include "pokemon/system/palette_manager.h"

#include "sgb_palette_data.h"

#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/diagnostics/log.h"
#include "rex_engine/gfx/rendering/scene_renderer_2d.h"

#include "rex_std/array.h"
#include "rex_std/bonus/utility.h"
#include "rex_std/span.h"

namespace pokemon
{
	DEFINE_LOG_CATEGORY(LogPaletteManager);

	namespace sgb = rex::gfx::sgb;
	using rex::gfx::PaletteRegister;

	namespace
	{
		// The shades of sprite palette 0 in GBPalNormal and LoadGBPal, %11010000 in the original
		constexpr PaletteRegister g_normal_obj0_shades = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_light, constants::g_shade_white, constants::g_shade_white);
		// FadePal4, home/fade.asm
		constexpr PaletteRegister g_default_obj1_shades = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_white, constants::g_shade_white);
		constexpr PaletteRegister g_white_shades = PaletteRegister::from_shades(constants::g_shade_white, constants::g_shade_white, constants::g_shade_white, constants::g_shade_white);

		// The colours of a scene. The original game sends these to the Super Game Boy as 2 packets (SendSGBPackets)
		struct SgbScene
		{
			// PAL_SET packet: the 4 palettes the scene uses
			rsl::array<SgbPalette, rex::gfx::sgb::g_num_palettes> palettes;
			// ATTR_BLK packet: which of those 4 palettes every part of the screen uses.
			// Data sets get applied in order, later data sets overwrite earlier ones
			rsl::span<const AttrBlkData> data_sets;
		};

		// ---------------------------------
		// ATTR_BLK packets, data/sgb/sgb_packets.asm
		// { control, inside, border, outside, { top left x, y }, { bottom right x, y } }
		// ---------------------------------
		constexpr rsl::array g_data_sets_whole_screen =
		{
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       0, 0, 0, {  0,  0 }, { 19, 17 } },
		};

		constexpr rsl::array g_data_sets_battle =
		{
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border | attr_blk::g_outside, 2, 2, 0, {  0, 12 }, { 19, 17 } }, // message box: pal 2
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       1, 1, 0, {  1,  0 }, { 10,  3 } }, // enemy HP bar: pal 1
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       0, 0, 0, { 10,  7 }, { 19, 10 } }, // player HP bar: pal 0
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       2, 2, 0, {  0,  4 }, {  8, 11 } }, // player mon: pal 2
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       3, 3, 0, { 11,  0 }, { 19,  6 } }, // enemy mon : pal 3
		};

		constexpr rsl::array g_data_sets_slots =
		{
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       1, 1, 0, {  0,  0 }, { 19, 11 } }, // "3" rows and top of screen: pal 1
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       2, 2, 0, {  0,  4 }, { 19,  9 } }, // "2" rows: pal 2
			AttrBlkData{ attr_blk::g_border,                                            3, 3, 0, {  0,  6 }, { 19,  7 } }, // "1" row: pal 3
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       0, 0, 0, {  4,  4 }, { 15,  9 } }, // slot reels: pal 0
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       0, 0, 0, {  0, 12 }, { 19, 17 } }, // message box: pal 0
		};

		constexpr rsl::array g_data_sets_title_screen =
		{
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       0, 0, 0, {  0,  0 }, { 19,  7 } }, // pokemon logo: pal 0
			AttrBlkData{ attr_blk::g_border,                                            1, 1, 0, {  0,  8 }, { 19,  9 } }, // version text: pal 1
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       2, 2, 0, {  0, 10 }, { 19, 17 } }, // player, mon, copyright text: pal 2
		};

		constexpr rsl::array g_data_sets_nidorino_intro =
		{
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       1, 1, 0, {  0,  0 }, { 19,  3 } }, // upper black bar: pal 1
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       0, 0, 0, {  0,  4 }, { 19, 13 } }, // letterbox: pal 0
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       1, 1, 0, {  0, 14 }, { 19, 17 } }, // lower black bar: pal 1
		};

		constexpr rsl::array g_data_sets_game_freak_intro =
		{
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border | attr_blk::g_outside, 1, 1, 0, {  5, 11 }, {  7, 13 } }, // falling stars (left): pal 1, GameFreak logo: pal 0
			AttrBlkData{ attr_blk::g_border,                                            2, 2, 0, {  8, 11 }, {  9, 13 } }, // falling stars (middle): pal 2
			AttrBlkData{ attr_blk::g_inside | attr_blk::g_border,                       3, 3, 0, { 12, 11 }, { 14, 13 } }, // falling stars (right): pal 3
		};

		// ---------------------------------
		// Scenes, PAL_SET packets in data/sgb/sgb_packets.asm
		// A palette of 0 in the original is PAL_ROUTE
		// ---------------------------------
		constexpr SgbScene g_scene_black            = { { SgbPalette::Black, SgbPalette::Black, SgbPalette::Black, SgbPalette::Black }, g_data_sets_battle };
		constexpr SgbScene g_scene_town_map         = { { SgbPalette::TownMap, SgbPalette::Route, SgbPalette::Route, SgbPalette::Route }, g_data_sets_whole_screen };
		constexpr SgbScene g_scene_slots            = { { SgbPalette::Slots1, SgbPalette::Slots2, SgbPalette::Slots3, SgbPalette::Slots4 }, g_data_sets_slots };
		constexpr SgbScene g_scene_title_screen     = { { SgbPalette::Logo2, SgbPalette::Logo1, SgbPalette::MewMon, SgbPalette::PurpleMon }, g_data_sets_title_screen };
		constexpr SgbScene g_scene_generic          = { { SgbPalette::MewMon, SgbPalette::Route, SgbPalette::Route, SgbPalette::Route }, g_data_sets_whole_screen };
		constexpr SgbScene g_scene_nidorino_intro   = { { SgbPalette::PurpleMon, SgbPalette::Black, SgbPalette::Route, SgbPalette::Route }, g_data_sets_nidorino_intro };
		constexpr SgbScene g_scene_game_freak_intro = { { SgbPalette::GameFreak, SgbPalette::RedMon, SgbPalette::Viridian, SgbPalette::BlueMon }, g_data_sets_game_freak_intro };

		// Returns nullptr if the scene isn't supported yet
		const SgbScene* find_sgb_scene(PaletteScene scene)
		{
			// SetPalFunctions, engine/gfx/palettes.asm
			switch (scene)
			{
			case PaletteScene::BattleBlack:        return &g_scene_black;
			case PaletteScene::TownMap:            return &g_scene_town_map;
			case PaletteScene::Slots:              return &g_scene_slots;
			case PaletteScene::TitleScreen:        return &g_scene_title_screen;
			case PaletteScene::NidorinoIntro:      return &g_scene_nidorino_intro;
			case PaletteScene::Generic:            return &g_scene_generic;
			case PaletteScene::GameFreakIntro:     return &g_scene_game_freak_intro;

			// The colours of these scenes depend on the game's state, which this port doesn't have yet
			case PaletteScene::Battle:             return nullptr; // needs the battle mons and their HP bar colours
			case PaletteScene::StatusScreen:       return nullptr; // needs the status screen's mon and HP bar colour
			case PaletteScene::Pokedex:            return nullptr; // needs the pokedex entry's mon
			case PaletteScene::Overworld:          return nullptr; // needs the current map and tileset
			case PaletteScene::PartyMenu:          return nullptr; // needs the party's HP bar colours
			case PaletteScene::PokemonWholeScreen: return nullptr; // needs the mon on screen
			case PaletteScene::TrainerCard:        return nullptr; // needs the obtained badges
			}

			return nullptr;
		}

		// PAL_SET: the colours of the 4 palettes of a scene, as they're uploaded to the renderer
		rex::gfx::ScreenPalettes scene_colors(const SgbScene& scene)
		{
			rex::gfx::ScreenPalettes screen_palettes{};

			// The Super Game Boy draws colour 0 of every palette with the same colour, colour 0 of the first palette.
			// In the original game every super palette has the same colour 0 anyway
			const Rgb shared_color0 = super_palette(scene.palettes[0]).colors[0];

			for (s32 palette_idx = 0; palette_idx < scene.palettes.size(); ++palette_idx)
			{
				const SuperPalette& src = super_palette(scene.palettes[palette_idx]);
				for (s32 shade = 0; shade < src.colors.size(); ++shade)
				{
					const Rgb& rgb = shade == 0 ? shared_color0 : src.colors[shade];
					const glm::vec4 color = rex::gfx::rgb555_to_linear_color(rgb.r, rgb.g, rgb.b);

					// The emulated LCD colours both the background and sprites with background palettes 0-3.
					// The overworld isn't drawn through the emulated LCD yet, its sprite pass reads sprite palette 0,
					// so the sprite palettes get the same colours
					const s32 color_idx = palette_idx * rex::gfx::g_num_colors_per_palette + shade;
					screen_palettes.bg[color_idx] = color;
					screen_palettes.obj[color_idx] = color;
				}
			}

			return screen_palettes;
		}

		// ATTR_BLK: write which palette every 8x8 pixel area of the screen uses into the attribute map
		void write_attribute_map(rex::gfx::Lcd& lcd, const SgbScene& scene)
		{
			for (const AttrBlkData& data_set : scene.data_sets)
			{
				const rsl::pointu8 top_left = data_set.top_left;
				const rsl::pointu8 bottom_right = data_set.bottom_right;
				REX_ASSERT_X(top_left.x <= bottom_right.x && bottom_right.x < sgb::g_attribute_map_width && top_left.y <= bottom_right.y && bottom_right.y < sgb::g_attribute_map_height,
					"ATTR_BLK rectangle ({}, {}) - ({}, {}) is outside of the attribute map", top_left.x, top_left.y, bottom_right.x, bottom_right.y);

				u8 control = data_set.control;
				u8 border_palette = data_set.border_palette;

				// A data set that only changes the inside or only the outside changes the border as well, using the same palette
				if (control == attr_blk::g_inside)
				{
					control |= attr_blk::g_border;
					border_palette = data_set.inside_palette;
				}
				else if (control == attr_blk::g_outside)
				{
					control |= attr_blk::g_border;
					border_palette = data_set.outside_palette;
				}

				for (s32 y = 0; y < sgb::g_attribute_map_height; ++y)
				{
					for (s32 x = 0; x < sgb::g_attribute_map_width; ++x)
					{
						const bool in_rect = x >= top_left.x && x <= bottom_right.x && y >= top_left.y && y <= bottom_right.y;
						const bool on_border = in_rect && (x == top_left.x || x == bottom_right.x || y == top_left.y || y == bottom_right.y);

						if (on_border)
						{
							if (rsl::has_flag(control, attr_blk::g_border))
							{
								lcd.write_sgb_attribute(x, y, border_palette);
							}
						}
						else if (in_rect)
						{
							if (rsl::has_flag(control, attr_blk::g_inside))
							{
								lcd.write_sgb_attribute(x, y, data_set.inside_palette);
							}
						}
						else if (rsl::has_flag(control, attr_blk::g_outside))
						{
							lcd.write_sgb_attribute(x, y, data_set.outside_palette);
						}
					}
				}
			}
		}
	}

	PaletteManager::PaletteManager(rex::gfx::Lcd& lcd)
		: m_lcd(lcd)
		, m_lcd_colors(rex::gfx::load_screen_palettes("Pokemon/palettes/dmg.json"))
		, m_scene()
		, m_default_scene(PaletteScene::Generic)
	{
		disable_sgb();
	}

	void PaletteManager::enable_sgb()
	{
		m_lcd.enable_sgb();
		apply_colors();
	}
	void PaletteManager::disable_sgb()
	{
		m_lcd.disable_sgb();
		apply_colors();
	}
	bool PaletteManager::is_sgb_enabled() const
	{
		return m_lcd.is_sgb_enabled();
	}

	void PaletteManager::set_scene(PaletteScene scene)
	{
		if (!find_sgb_scene(scene))
		{
			REX_WARN(LogPaletteManager, "The Super Game Boy colours of scene '{}' are not supported yet, keeping the current colours", rsl::enum_refl::enum_name(scene));
			return;
		}

		m_scene = scene;

		// The colours of the Game Boy's LCD are the same for every scene
		if (is_sgb_enabled())
		{
			apply_colors();
		}
	}
	void PaletteManager::use_default_scene()
	{
		set_scene(m_default_scene);
	}

	PaletteRegisters PaletteManager::registers() const
	{
		const rex::gfx::LcdRegisters lcd_registers = m_lcd.registers();
		return PaletteRegisters{ lcd_registers.bg_palette, lcd_registers.obj_palette0, lcd_registers.obj_palette1 };
	}
	void PaletteManager::set_registers(const PaletteRegisters& registers)
	{
		rex::gfx::LcdRegisters lcd_registers = m_lcd.registers();
		lcd_registers.bg_palette = registers.bg;
		lcd_registers.obj_palette0 = registers.obj0;
		lcd_registers.obj_palette1 = registers.obj1;
		m_lcd.set_registers(lcd_registers);
	}
	void PaletteManager::set_bg(PaletteRegister palette)
	{
		PaletteRegisters new_registers = registers();
		new_registers.bg = palette;
		set_registers(new_registers);
	}
	void PaletteManager::set_obj0(PaletteRegister palette)
	{
		PaletteRegisters new_registers = registers();
		new_registers.obj0 = palette;
		set_registers(new_registers);
	}
	void PaletteManager::set_obj1(PaletteRegister palette)
	{
		PaletteRegisters new_registers = registers();
		new_registers.obj1 = palette;
		set_registers(new_registers);
	}

	void PaletteManager::use_normal()
	{
		PaletteRegisters new_registers = registers();
		new_registers.bg = g_identity_shades;
		new_registers.obj0 = g_normal_obj0_shades;
		set_registers(new_registers);
	}
	void PaletteManager::use_default()
	{
		set_registers({ g_identity_shades, g_normal_obj0_shades, g_default_obj1_shades });
	}
	void PaletteManager::use_white_out()
	{
		set_registers({ g_white_shades, g_white_shades, g_white_shades });
	}

	void PaletteManager::apply_colors()
	{
		// If SGB is disabled or if we don't have any palettes for SGB
		// that means we're rendering native game boy colors
		// so we use the palettes for that
		if (!is_sgb_enabled() || !m_scene.has_value())
		{
			rex::gfx::scene_renderer::instance()->set_palettes(m_lcd_colors);
			return;
		}

		// set_scene only accepts scenes that are supported
		const SgbScene* scene = find_sgb_scene(m_scene.value());
		rex::gfx::scene_renderer::instance()->set_palettes(scene_colors(*scene));
		write_attribute_map(m_lcd, *scene);
	}
}

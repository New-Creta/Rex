#include "pokemon/system/super_game_boy.h"

#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/gfx/rendering/scene_renderer_2d.h"

namespace pokemon
{
	namespace sgb = rex::gfx::sgb;

	namespace
	{
		// The RGB macro: a colour with 5 bits per channel (0-31)
		struct Rgb
		{
			u8 r;
			u8 g;
			u8 b;
		};

		// A palette holds 1 colour per shade, from shade 0 (white) to shade 3 (black)
		struct SuperPalette
		{
			rsl::array<Rgb, rex::gfx::g_num_colors_per_palette> colors;
		};

		// SuperPalettes, data/sgb/sgb_palettes.asm (Red version)
		// Entries correspond to SgbPalette
		constexpr SuperPalette g_super_palettes[] =
		{
			{ { { { 31,29,31 }, { 21,28,11 }, { 20,26,31 }, { 3,2,2 } } } }, // Route
			{ { { { 31,29,31 }, { 25,28,27 }, { 20,26,31 }, { 3,2,2 } } } }, // Pallet
			{ { { { 31,29,31 }, { 17,26,3 }, { 20,26,31 }, { 3,2,2 } } } }, // Viridian
			{ { { { 31,29,31 }, { 23,25,16 }, { 20,26,31 }, { 3,2,2 } } } }, // Pewter
			{ { { { 31,29,31 }, { 17,20,30 }, { 20,26,31 }, { 3,2,2 } } } }, // Cerulean
			{ { { { 31,29,31 }, { 27,20,27 }, { 20,26,31 }, { 3,2,2 } } } }, // Lavender
			{ { { { 31,29,31 }, { 30,18,0 }, { 20,26,31 }, { 3,2,2 } } } }, // Vermilion
			{ { { { 31,29,31 }, { 16,30,22 }, { 20,26,31 }, { 3,2,2 } } } }, // Celadon
			{ { { { 31,29,31 }, { 31,15,22 }, { 20,26,31 }, { 3,2,2 } } } }, // Fuchsia
			{ { { { 31,29,31 }, { 26,10,6 }, { 20,26,31 }, { 3,2,2 } } } }, // Cinnabar
			{ { { { 31,29,31 }, { 22,14,24 }, { 20,26,31 }, { 3,2,2 } } } }, // Indigo
			{ { { { 31,29,31 }, { 27,27,3 }, { 20,26,31 }, { 3,2,2 } } } }, // Saffron
			{ { { { 31,29,31 }, { 20,26,31 }, { 17,23,10 }, { 3,2,2 } } } }, // TownMap
			{ { { { 31,29,31 }, { 30,30,17 }, { 17,23,10 }, { 21,0,4 } } } }, // Logo1
			{ { { { 31,29,31 }, { 30,30,17 }, { 18,18,24 }, { 7,7,16 } } } }, // Logo2
			{ { { { 31,29,31 }, { 24,20,30 }, { 11,20,30 }, { 3,2,2 } } } }, // Pal0F
			{ { { { 31,29,31 }, { 30,22,17 }, { 16,14,19 }, { 3,2,2 } } } }, // MewMon
			{ { { { 31,29,31 }, { 18,20,27 }, { 11,15,23 }, { 3,2,2 } } } }, // BlueMon
			{ { { { 31,29,31 }, { 31,20,10 }, { 26,10,6 }, { 3,2,2 } } } }, // RedMon
			{ { { { 31,29,31 }, { 21,25,29 }, { 14,19,25 }, { 3,2,2 } } } }, // CyanMon
			{ { { { 31,29,31 }, { 27,22,24 }, { 21,15,23 }, { 3,2,2 } } } }, // PurpleMon
			{ { { { 31,29,31 }, { 28,20,15 }, { 21,14,9 }, { 3,2,2 } } } }, // BrownMon
			{ { { { 31,29,31 }, { 20,26,16 }, { 9,20,11 }, { 3,2,2 } } } }, // GreenMon
			{ { { { 31,29,31 }, { 30,22,24 }, { 28,15,21 }, { 3,2,2 } } } }, // PinkMon
			{ { { { 31,29,31 }, { 31,28,14 }, { 26,20,0 }, { 3,2,2 } } } }, // YellowMon
			{ { { { 31,29,31 }, { 26,21,22 }, { 15,15,18 }, { 3,2,2 } } } }, // GreyMon
			{ { { { 31,29,31 }, { 26,21,22 }, { 27,20,6 }, { 3,2,2 } } } }, // Slots1
			{ { { { 31,29,31 }, { 31,31,17 }, { 25,17,21 }, { 3,2,2 } } } }, // Slots2
			{ { { { 31,29,31 }, { 22,31,16 }, { 25,17,21 }, { 3,2,2 } } } }, // Slots3
			{ { { { 31,29,31 }, { 16,19,29 }, { 25,17,21 }, { 3,2,2 } } } }, // Slots4
			{ { { { 31,29,31 }, { 7,7,7 }, { 2,3,3 }, { 3,2,2 } } } }, // Black
			{ { { { 31,29,31 }, { 30,26,15 }, { 9,20,11 }, { 3,2,2 } } } }, // GreenBar
			{ { { { 31,29,31 }, { 30,26,15 }, { 26,20,0 }, { 3,2,2 } } } }, // YellowBar
			{ { { { 31,29,31 }, { 30,26,15 }, { 26,10,6 }, { 3,2,2 } } } }, // RedBar
			{ { { { 31,29,31 }, { 30,22,17 }, { 11,15,23 }, { 3,2,2 } } } }, // Badge
			{ { { { 31,29,31 }, { 21,14,9 }, { 18,24,22 }, { 3,2,2 } } } }, // Cave
			{ { { { 31,29,31 }, { 31,28,14 }, { 24,20,10 }, { 3,2,2 } } } }, // GameFreak
		};
		static_assert(sizeof(g_super_palettes) / sizeof(g_super_palettes[0]) == static_cast<s32>(SgbPalette::Count), "There must be a super palette for every SgbPalette");

		const SuperPalette& super_palette(SgbPalette palette)
		{
			REX_ASSERT_X(palette < SgbPalette::Count, "Invalid super palette {}", static_cast<s32>(palette));
			return g_super_palettes[static_cast<s32>(palette)];
		}
	}

	SuperGameBoy::SuperGameBoy(rex::gfx::Lcd& lcd)
		: m_lcd(lcd)
		, m_palettes()
	{}

	void SuperGameBoy::load()
	{
		// The original game sends the palettes to the Super Game Boy here (PAL_TRN).
		// They're kept in ROM instead, PAL_SET reads them from there
		m_lcd.enable_sgb();
	}

	bool SuperGameBoy::is_enabled() const
	{
		return m_lcd.is_sgb_enabled();
	}

	void SuperGameBoy::pal_set(const PalPacket& packet)
	{
		// The Super Game Boy draws colour 0 of every palette with the same colour, colour 0 of the first palette.
		// In the original game every super palette has the same colour 0 anyway
		const Rgb shared_color0 = super_palette(packet.palettes[0]).colors[0];

		for (s32 palette_idx = 0; palette_idx < packet.palettes.size(); ++palette_idx)
		{
			const SuperPalette& src = super_palette(packet.palettes[palette_idx]);
			for (s32 shade = 0; shade < src.colors.size(); ++shade)
			{
				const Rgb& rgb = shade == 0 ? shared_color0 : src.colors[shade];
				const glm::vec4 color = rex::gfx::rgb555_to_linear_color(rgb.r, rgb.g, rgb.b);

				// The emulated LCD colours both the background and sprites with background palettes 0-3.
				// The overworld isn't drawn through the emulated LCD yet, its sprite pass reads sprite palette 0,
				// so the sprite palettes get the same colours
				const s32 color_idx = palette_idx * rex::gfx::g_num_colors_per_palette + shade;
				m_palettes.bg[color_idx] = color;
				m_palettes.obj[color_idx] = color;
			}
		}

		rex::gfx::scene_renderer::instance()->set_palettes(m_palettes);
	}

	void SuperGameBoy::attr_blk(const BlkPacket& packet)
	{
		for (s32 i = 0; i < packet.num_data_sets; ++i)
		{
			const AttrBlkData& data_set = packet.data_sets[i];
			REX_ASSERT_X(data_set.x1 <= data_set.x2 && data_set.x2 < sgb::g_attribute_map_width && data_set.y1 <= data_set.y2 && data_set.y2 < sgb::g_attribute_map_height,
				"ATTR_BLK rectangle ({}, {}) - ({}, {}) is outside of the attribute map", data_set.x1, data_set.y1, data_set.x2, data_set.y2);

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
					const bool in_rect = x >= data_set.x1 && x <= data_set.x2 && y >= data_set.y1 && y <= data_set.y2;
					const bool on_border = in_rect && (x == data_set.x1 || x == data_set.x2 || y == data_set.y1 || y == data_set.y2);

					if (on_border)
					{
						if (control & attr_blk::g_border)
						{
							m_lcd.write_sgb_attribute(x, y, border_palette);
						}
					}
					else if (in_rect)
					{
						if (control & attr_blk::g_inside)
						{
							m_lcd.write_sgb_attribute(x, y, data_set.inside_palette);
						}
					}
					else if (control & attr_blk::g_outside)
					{
						m_lcd.write_sgb_attribute(x, y, data_set.outside_palette);
					}
				}
			}
		}
	}
}

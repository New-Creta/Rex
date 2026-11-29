#include "rex_engine/gfx/rendering/palettes.h"

#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/text_processing/json.h"

#include "glm/exponential.hpp"

namespace rex
{
	namespace gfx
	{
		namespace internal
		{
			s32 hex_digit_value(char c)
			{
				if (c >= '0' && c <= '9') return c - '0';
				if (c >= 'a' && c <= 'f') return c - 'a' + 10;
				if (c >= 'A' && c <= 'F') return c - 'A' + 10;

				REX_ASSERT("Invalid hex digit in colour: {}", c);
				return 0;
			}

			// Parse a colour in the format "#RRGGBB"
			glm::vec4 parse_hex_color(rsl::string_view hex)
			{
				REX_ASSERT_X(hex.length() == 7 && hex[0] == '#', "Colours must be specified as \"#RRGGBB\", found: {}", hex);

				auto channel = [&](s32 idx)
					{
						return static_cast<u8>(hex_digit_value(hex[idx]) * 16 + hex_digit_value(hex[idx + 1]));
					};

				return srgb_to_linear_color(channel(1), channel(3), channel(5));
			}

			f32 srgb_to_linear(u8 channel)
			{
				const f32 c = channel / 255.0f;
				return c <= 0.04045f
					? c / 12.92f
					: glm::pow((c + 0.055f) / 1.055f, 2.4f);
			}

			void load_palettes(const rex::json::json& palettesJson, glm::vec4* dst)
			{
				s32 num_palettes = static_cast<s32>(palettesJson.size());
				REX_ASSERT_X(num_palettes >= 1 && num_palettes <= g_num_color_palettes, "Expected between 1 and {} palettes, found {}", g_num_color_palettes, num_palettes);

				for (s32 palette_idx = 0; palette_idx < g_num_color_palettes; ++palette_idx)
				{
					// Palettes that aren't specified copy the first one
					const rex::json::json& palette_json = palettesJson[palette_idx < num_palettes ? palette_idx : 0];
					REX_ASSERT_X(palette_json.size() == g_num_colors_per_palette, "A palette must have exactly {} colours", g_num_colors_per_palette);

					for (s32 shade = 0; shade < g_num_colors_per_palette; ++shade)
					{
						dst[palette_idx * g_num_colors_per_palette + shade] = parse_hex_color(palette_json[shade].get<rsl::string_view>());
					}
				}
			}
		}

		glm::vec4 srgb_to_linear_color(u8 red, u8 green, u8 blue)
		{
			return glm::vec4(internal::srgb_to_linear(red), internal::srgb_to_linear(green), internal::srgb_to_linear(blue), 1.0f);
		}

		glm::vec4 rgb555_to_linear_color(u8 red, u8 green, u8 blue)
		{
			REX_ASSERT_X(red <= 31 && green <= 31 && blue <= 31, "Channels of a 5 bit colour range from 0 to 31, found ({}, {}, {})", red, green, blue);

			// Scale 0-31 up to 0-255 by repeating the top bits in the bottom bits, so 0 maps to 0 and 31 maps to 255
			auto expand = [](u8 channel) { return static_cast<u8>((channel << 3) | (channel >> 2)); };
			return srgb_to_linear_color(expand(red), expand(green), expand(blue));
		}

		ScreenPalettes load_screen_palettes(rsl::string_view filepath)
		{
			rex::json::json content = rex::json::read_from_file(filepath);

			ScreenPalettes palettes{};
			internal::load_palettes(content["bg"], palettes.bg);
			internal::load_palettes(content["obj"], palettes.obj);

			return palettes;
		}
	}
}
#include "pokemon/system/gfx_library.h"

#include "pokemon/system/hardware.h"

#include "rex_engine/text_processing/json.h"

namespace pokemon
{
	GfxLibrary::GfxLibrary()
	{
		rex::json::json manifest = rex::json::read_from_file("Pokemon/gfx/gfx.json");
		for (const rex::json::json& entry : manifest)
		{
			if (!entry.contains("path"))
			{
				continue; // eg. comments
			}

			rex::Tiles2bppOptions options{};
			options.column_major = entry.value("column_major", false);
			options.remove_duplicates = entry.value("remove_duplicates", false);
			if (entry.contains("preserve"))
			{
				for (const rex::json::json& idx : entry["preserve"])
				{
					options.preserved.push_back(idx.get<s32>());
				}
			}

			m_options.emplace(rsl::string(entry["path"].get<rsl::string_view>()), rsl::move(options));
		}
	}

	rsl::vector<u8> GfxLibrary::load(rsl::string_view path, s32* outWidthInTiles, s32* outHeightInTiles) const
	{
		rsl::vector<u8> tiles;

		auto it = m_options.find(rsl::string(path));
		const rex::Tiles2bppOptions default_options{};
		rex::load_png_as_2bpp_tiles(path, tiles, it != m_options.cend() ? it->value : default_options, outWidthInTiles, outHeightInTiles);

		return tiles;
	}

	s32 GfxLibrary::load_into_vram(Hardware& hw, u16 dstOffsetInVram, rsl::string_view path) const
	{
		rsl::vector<u8> tiles = load(path);
		hw.copy_tile_data(dstOffsetInVram, tiles.data(), tiles.size());
		return tiles.size() / rex::gfx::lcd::g_num_bytes_per_tile;
	}
}

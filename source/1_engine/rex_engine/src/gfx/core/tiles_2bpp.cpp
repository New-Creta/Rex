#include "rex_engine/gfx/core/tiles_2bpp.h"

#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/filesystem/vfs.h"
#include "rex_engine/serialization/image_loading.h"

#include "rex_std/algorithm.h"

namespace rex
{
	namespace
	{
		constexpr s32 g_tile_size_px = 8;
		constexpr s32 g_num_bytes_per_tile = 16;

		// Convert an 8 bit grayscale pixel into a Game Boy colour index
		// White is colour index 0, black is colour index 3
		u8 gray_to_color_index(u8 gray)
		{
			return 3 - (gray >> 6);
		}

		// Convert a single 8x8 tile of the image into 2bpp format
		void append_tile(const ImageLoadResult& image, s32 tileX, s32 tileY, rsl::vector<u8>& out)
		{
			for (s32 row = 0; row < g_tile_size_px; ++row)
			{
				const s32 pixel_y = tileY * g_tile_size_px + row;
				const u8* src = image.data.get() + (pixel_y * image.width) + (tileX * g_tile_size_px);

				// One byte per bitplane, the leftmost pixel is stored in the most significant bit
				u8 low_bitplane = 0;
				u8 high_bitplane = 0;
				for (s32 col = 0; col < g_tile_size_px; ++col)
				{
					const u8 color_idx = gray_to_color_index(src[col]);
					const s32 bit = 7 - col;
					low_bitplane |= static_cast<u8>((color_idx & 1) << bit);
					high_bitplane |= static_cast<u8>(((color_idx >> 1) & 1) << bit);
				}

				out.push_back(low_bitplane);
				out.push_back(high_bitplane);
			}
		}

		bool tile_exists(const rsl::vector<u8>& tiles, s32 numTiles, const u8* tile)
		{
			for (s32 i = 0; i < numTiles; ++i)
			{
				const u8* existing = tiles.data() + i * g_num_bytes_per_tile;
				s32 byte_idx = 0;
				while (byte_idx < g_num_bytes_per_tile && existing[byte_idx] == tile[byte_idx])
				{
					++byte_idx;
				}

				if (byte_idx == g_num_bytes_per_tile)
				{
					return true;
				}
			}
			return false;
		}

		// Same algorithm as pokered's tools/gfx --remove-duplicates
		// Preserved indices refer to the tile's index after the tiles before it got removed
		void remove_duplicates(rsl::vector<u8>& tiles, rsl::vector<s32> preserved)
		{
			const s32 num_src_tiles = tiles.size() / g_num_bytes_per_tile;
			rsl::vector<u8> result;
			result.reserve(tiles.size());

			s32 num_removed = 0;
			for (s32 src_idx = 0; src_idx < num_src_tiles; ++src_idx)
			{
				const u8* tile = tiles.data() + src_idx * g_num_bytes_per_tile;
				const s32 current_idx = src_idx - num_removed;
				const bool is_preserved = rsl::find(preserved.cbegin(), preserved.cend(), current_idx) != preserved.cend();

				if (!is_preserved && tile_exists(result, result.size() / g_num_bytes_per_tile, tile))
				{
					// Removing a tile shifts every preserved index after it
					for (s32& preserved_idx : preserved)
					{
						if (preserved_idx >= current_idx)
						{
							--preserved_idx;
						}
					}
					++num_removed;
					continue;
				}

				for (s32 i = 0; i < g_num_bytes_per_tile; ++i)
				{
					result.push_back(tile[i]);
				}
			}

			tiles = rsl::move(result);
		}
	}

	void load_png_as_2bpp_tiles(rsl::string_view path, rsl::vector<u8>& out, const Tiles2bppOptions& options, s32* outWidthInTiles, s32* outHeightInTiles)
	{
		rex::memory::Blob content = rex::vfs::instance()->read_file(path);
		REX_ASSERT_X(content.size() > 0, "Failed to read image at {}", path);

		// The decoded 8 bit image only exists for the duration of the conversion
		ImageLoadResult image = load_image(content, 1);
		REX_ASSERT_X(image.width % g_tile_size_px == 0 && image.height % g_tile_size_px == 0, "Image size must be a multiple of the tile size to convert to 2bpp. path: {} width: {} height: {}", path, image.width, image.height);

		const s32 width_in_tiles = image.width / g_tile_size_px;
		const s32 height_in_tiles = image.height / g_tile_size_px;

		rsl::vector<u8> tiles;
		tiles.reserve(width_in_tiles * height_in_tiles * g_num_bytes_per_tile);
		if (options.column_major)
		{
			for (s32 x = 0; x < width_in_tiles; ++x)
				for (s32 y = 0; y < height_in_tiles; ++y)
					append_tile(image, x, y, tiles);
		}
		else
		{
			for (s32 y = 0; y < height_in_tiles; ++y)
				for (s32 x = 0; x < width_in_tiles; ++x)
					append_tile(image, x, y, tiles);
		}

		if (options.remove_duplicates)
		{
			remove_duplicates(tiles, options.preserved);
		}

		out.reserve(out.size() + tiles.size());
		for (u8 byte : tiles)
		{
			out.push_back(byte);
		}

		if (outWidthInTiles) *outWidthInTiles = width_in_tiles;
		if (outHeightInTiles) *outHeightInTiles = height_in_tiles;
	}
}
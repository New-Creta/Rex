#pragma once

#include "rex_engine/engine/types.h"

#include "rex_std/string_view.h"
#include "rex_std/vector.h"

namespace rex
{
	// Options to convert a png into the Game Boy's 2bpp tile format
	// These mirror the options of the tools used to build the original games (rgbgfx and pokered's tools/gfx)
	struct Tiles2bppOptions
	{
		// Read tiles top to bottom, then left to right, instead of left to right, then top to bottom (rgbgfx -Z)
		bool column_major = false;
		// Remove tiles that are a duplicate of an earlier tile (tools/gfx --remove-duplicates)
		bool remove_duplicates = false;
		// Indices of tiles that are never removed as duplicate (tools/gfx --preserve)
		rsl::vector<s32> preserved;
	};

	// Load a png and convert it into the Game Boy's native 2bpp tile format, appending the tiles to the output.
	// Every 8x8 tile takes up 16 bytes, 2 bytes per row of pixels.
	// The first byte of a row holds the low bit of each pixel's colour index, the second byte holds the high bit.
	// The most significant bit of each byte is the leftmost pixel.
	// White pixels become colour index 0, black pixels colour index 3.
	// The image's width and height (in tiles) are optionally returned
	void load_png_as_2bpp_tiles(rsl::string_view path, rsl::vector<u8>& out, const Tiles2bppOptions& options = Tiles2bppOptions(), s32* outWidthInTiles = nullptr, s32* outHeightInTiles = nullptr);
}
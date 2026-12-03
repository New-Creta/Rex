#pragma once

#include "rex_engine/assets/asset.h"
#include "rex_engine/engine/types_2d.h"

#include "rex_std/bonus/math.h"
#include "rex_std/memory.h"

namespace rex
{
	namespace gfx
	{
		class UnorderedAccessBuffer;
	}

	// To render a tileset, you need a few things
	// 1) the tile data, obviously
	// 2) the blockset
	//		  an abstraction on top. This allows for more modular design. A block is a 4x4 matrix holding tile indices into the tileset
	// 3) tile dimensions, holding the width and height of a single tile, in pixels
	//
	// The tile data is stored the same way the Game Boy stored it in VRAM, in its native 2 bits per pixel format.
	// Every 8x8 tile takes up 16 bytes, 2 bytes for every row of 8 pixels.
	// The first byte of a row holds the low bit of each pixel's colour index, the second byte holds the high bit.
	// The most significant bit of each byte is the leftmost pixel.
	// Colour index 0 is the lightest shade, 3 the darkest. Which shade gets drawn is decided by the palette at render time.
	// The data only lives on the GPU, shaders decode it manually. There is no CPU copy and no texture.
	class TilesetAsset : public Asset
	{
	public:
		// Number of bytes a single 8x8 tile takes up in 2bpp format
		static constexpr s32 s_num_bytes_per_tile = 16;
		// The Game Boy's 2bpp format only supports tiles of 8x8 pixels
		static constexpr s32 s_tile_width_px = 8;
		static constexpr s32 s_tile_height_px = 8;

		TilesetAsset(rsl::pointi8 tileSize, s32 numTiles, rsl::unique_ptr<gfx::UnorderedAccessBuffer> tileData);
		~TilesetAsset() override;

		// The tile data in the Game Boy's 2bpp format, 16 bytes per tile, stored on the GPU
		const gfx::UnorderedAccessBuffer* tile_data() const;

		rsl::pointi8 tile_size() const;
		s32 num_tiles() const;

	private:
		rsl::unique_ptr<gfx::UnorderedAccessBuffer> m_tile_data;

		// Store how big the tiles are in pixels
		rsl::pointi8 m_tile_size;
		// Store how many tiles are stored in the tile data
		s32 m_num_tiles;
	};

}
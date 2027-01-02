#pragma once

#include "rex_engine/engine/types.h"

namespace rex
{
	RSL_CREATE_STRONG_TYPE(BlockCount, s32);
	RSL_CREATE_STRONG_TYPE(SquareCount, s32);
	RSL_CREATE_STRONG_TYPE(TileCount, s32);

	// Which tile to draw, as an index into a set of tiles. Tile maps, blocks and sprites hold these.
	// Not to be confused with tile data, which is the pixels of a tile
	using TileID = u8;
}
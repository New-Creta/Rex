#include "rex_engine/assets/tileset_asset.h"

#include "rex_engine/gfx/resources/unordered_access_buffer.h"

namespace rex
{
	TilesetAsset::TilesetAsset(rsl::pointi8 tileSize, s32 numTiles, rsl::unique_ptr<gfx::UnorderedAccessBuffer> tileData)
		: m_tile_data(rsl::move(tileData))
		, m_tile_size(tileSize)
		, m_num_tiles(numTiles)
	{}

	TilesetAsset::~TilesetAsset() = default;

	const gfx::UnorderedAccessBuffer* TilesetAsset::tile_data() const
	{
		return m_tile_data.get();
	}

	rsl::pointi8 TilesetAsset::tile_size() const
	{
		return m_tile_size;
	}

	s32 TilesetAsset::num_tiles() const
	{
		return m_num_tiles;
	}
}
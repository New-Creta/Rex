#include "rex_engine/assets/blockset.h"

namespace rex
{
	Block::Block()
	{
		m_tile_indices.fill(s_invalid_tile_index);
	}
	Block::Block(const indices_array& tileIndices)
		: m_tile_indices(tileIndices)
	{

	}

	void Block::set_all(TileID tileId)
	{
		m_tile_indices.fill(tileId);
	}

	TileID Block::index_at(s8 idx) const
	{
		return m_tile_indices[idx];
	}
	TileID Block::index_at(rsl::pointi8 coord) const
	{
		s8 idx = coord.y * s_num_tiles_per_row + coord.x;
		return m_tile_indices[idx];
	}

	void Block::read_row(s32 rowIdx, TileID* dstBuff, s32 dstBuffSize) const
	{
		const TileID* start = m_tile_indices.data() + (rowIdx * s_num_tiles_per_row);
		rsl::memcpy(dstBuff, start, rsl::min<s32>(dstBuffSize, s_num_tiles_per_row));
	}

	rsl::random_access_iterator<TileID> Block::begin()
	{
		return m_tile_indices.begin();
	}
	rsl::const_random_access_iterator<TileID> Block::begin() const
	{
		return m_tile_indices.begin();
	}
	rsl::const_random_access_iterator<TileID> Block::cbegin() const
	{
		return m_tile_indices.cbegin();
	}

	rsl::random_access_iterator<TileID> Block::end()
	{
		return m_tile_indices.end();
	}
	rsl::const_random_access_iterator<TileID> Block::end() const
	{
		return m_tile_indices.end();
	}
	rsl::const_random_access_iterator<TileID> Block::cend() const
	{
		return m_tile_indices.cend();
	}

	s8 Block::num_tiles()
	{
		return s_num_tiles;
	}
	s8 Block::num_tiles_per_row()
	{
		return s_num_tiles_per_row;
	}
	s8 Block::num_tiles_per_column()
	{
		return s_num_tiles_per_column;
	}

  Blockset::Blockset(TilesetAsset* tileset, rsl::unique_array<Block> blocks)
    : m_tileset(tileset)
    , m_blocks(rsl::move(blocks))
  {

  }

  const Block& Blockset::block(s32 idx) const
  {
    return m_blocks[idx];
  }

  const TilesetAsset* Blockset::tileset() const
  {
    return m_tileset;
  }
}
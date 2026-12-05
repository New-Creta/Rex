#include "rex_engine/serialization/text_loaders/tileset_loader_json.h"

#include "rex_engine/assets/tileset_asset.h"

#include "rex_engine/engine/asset_db.h"
#include "rex_engine/filesystem/filesystem.h"
#include "rex_engine/text_processing/json.h"
#include "rex_engine/gfx/core/tiles_2bpp.h"

#include "rex_engine/gfx/resources/unordered_access_buffer.h"
#include "rex_engine/gfx/graphics.h"
#include "rex_engine/gfx/system/render_context.h"

#include "rex_std/bonus/math.h"
#include "rex_std/vector.h"

namespace rex
{
	TilesetLoaderJson::TilesetLoaderJson()
		: AssetLoader(
			{
				rsl::version(0, 0, 1),
				{ ".json" }
			})
	{}

	rsl::unique_ptr<Asset> TilesetLoaderJson::load(rsl::string_view assetPath, LoadFlags loadFlags)
	{
		REX_ASSERT_X(loadFlags == LoadFlags::None, "Tilesets cannot be partially loaded, therefore load flags should always be none");

		rex::json::json json_content = rex::json::read_from_file(assetPath);

		rsl::pointi8 tile_size{};
		tile_size.x = json_content["tile_size"]["x"];
		tile_size.y = json_content["tile_size"]["y"];
		REX_ASSERT_X(tile_size.x == TilesetAsset::s_tile_width_px && tile_size.y == TilesetAsset::s_tile_height_px, "Tilesets are stored in 2bpp format, which only supports tiles of 8x8 pixels");

		// The tileset is either a single image, or a list of images.
		// A list of images is placed one after the other, like the original game copying multiple graphics into VRAM
		rsl::vector<u8> tile_data;
		const rex::json::json& tileset_json = json_content["tileset"];
		if (tileset_json.is_array())
		{
			for (const rex::json::json& image_path : tileset_json)
			{
				load_png_as_2bpp_tiles(image_path.get<rsl::string_view>(), tile_data);
			}
		}
		else
		{
			load_png_as_2bpp_tiles(tileset_json.get<rsl::string_view>(), tile_data);
		}

		// Optionally reserve extra tiles at the end of the tileset. These stay blank (colour index 0)
		// This is useful when the tile indices used by a tilemap go past the tiles that got loaded
		s32 num_tiles = tile_data.size() / TilesetAsset::s_num_bytes_per_tile;
		num_tiles = rsl::max(num_tiles, json_content.value("num_tiles", 0));
		tile_data.resize(num_tiles * TilesetAsset::s_num_bytes_per_tile, 0);

		rsl::unique_ptr<rex::gfx::UnorderedAccessBuffer> gpu_tile_data = rex::gfx::gal::instance()->create_unordered_access_buffer(tile_data.size(), tile_data.data());

		// Tile data never changes after loading and is only read by the pixel shader
		auto render_ctx = rex::gfx::gal::instance()->new_render_ctx(nullptr, "Tileset Upload");
		render_ctx->transition_buffer(gpu_tile_data.get(), rex::gfx::ResourceState::PixelShaderResource);

		return rsl::make_unique<TilesetAsset>(tile_size, num_tiles, rsl::move(gpu_tile_data));
	}
	void TilesetLoaderJson::hydrate_asset(Asset* asset, rsl::string_view assetPath)
	{
		REX_UNUSED_PARAM(asset);
		REX_UNUSED_PARAM(assetPath);

		REX_ASSERT("Cannot hydra tiletsets as they cannot be partially loaded");
		// Nothing to implement
	}

}
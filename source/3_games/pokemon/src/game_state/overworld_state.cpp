#include "pokemon/game_state/overworld_state.h"

#include "pokemon/constants/render_constants.h"

#include "rex_engine/cmdline/cmdline.h"
#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/engine/asset_db.h"
#include "rex_engine/engine/engine.h"
#include "rex_engine/filesystem/file.h"
#include "rex_engine/filesystem/path.h"
#include "rex_engine/gfx/graphics.h"
#include "rex_engine/gfx/rendering/scene_renderer_2d.h"
#include "rex_engine/math/coords.h"

namespace pokemon
{
	namespace
	{
		// In the original game, a single iteration of OverworldLoop takes 2 frames.
		// That's why the player moves 2 pixels every 2 frames, taking 16 frames to walk 1 square
		constexpr s32 g_num_frames_per_overworld_loop = 2;
	}

	OverworldState::OverworldState(GameContext& ctx)
		: StateTask(
			[this]() { begin(); },
			[this](s32 frameIdx) { return tick(frameIdx); },
			[this]() { end(); }
		)
		, m_ctx(ctx)
		, m_active_map(nullptr)
	{

	}

	void OverworldState::begin()
	{
		// The overworld isn't drawn through the emulated LCD yet, but through the scene renderer's tilemap and sprite passes
		rex::gfx::scene_renderer::instance()->set_lcd_frame(nullptr);

		// The overworld stays loaded when another state takes over (eg. a battle is drawn on top of it)
		// The player's input bindings can't be removed either, so the player has to stay alive
		if (m_player_character)
		{
			return;
		}

		// We don't want any assets, script, resource, to magically load in another one, all of this needs to be explicitly defined in data, not in code.
		// However, knowing what to load when the game boots up is tricky to specify in data.
		// It's a bit of a chicken and egg problem. To just get it over with, we have a startup save file
		// This acts like any other save file and holds all the data to initialize the game on first startup
		// Any other save file gets loaded on top of this save file, overwriting data where needed
		SaveFile startup_save_file = load_startup_savefile();

		init_map(startup_save_file);
		init_player(startup_save_file);
		init_camera();
	}
	GameState OverworldState::tick(s32 frameIdx)
	{
		if (frameIdx % g_num_frames_per_overworld_loop == 0)
		{
			// Tick all objects in the scene that require ticking
			m_player_character->tick();
		}

		m_camera->set_pos(m_player_character->pos());

		// this likely doesn't need to happen every frame..
		update_render_info();

		return GameState::Overworld;
	}
	void OverworldState::end()
	{
		rex::gfx::scene_renderer::instance()->set_lcd_frame(&m_ctx.hw.lcd());
	}

	SaveFile OverworldState::load_startup_savefile() const
	{
		rex::scratch_string default_startup_save_filepath = rex::path::join(rex::engine::instance()->project_root(), "startup_save_file.json");
		rsl::string startup_save_filepath(rex::cmdline::instance()->get_argument("StartupSaveFile").value_or(default_startup_save_filepath));
		REX_ASSERT_X(rex::file::exists(startup_save_filepath), "startup save filepath does not exist.");
		return SaveFile(startup_save_filepath);
	}

	void OverworldState::init_map(const SaveFile& saveFile)
	{
		m_active_map = rex::asset_db::instance()->load<rex::Map>(saveFile.current_map_filepath);
		m_scene_blockmap = rsl::make_unique<GameBlockMap>(m_active_map);
	}
	void OverworldState::init_player(const SaveFile& saveFile)
	{
		rex::WorldCoordConverter world_coord_converter = m_active_map->create_world_coord_converter();

		m_player_character = rsl::make_unique<PlayerCharacter>();
		m_player_character->set_pos(world_coord_converter.to_pixel_coord(saveFile.position));
	}
	void OverworldState::init_camera()
	{
		rex::PixelCoord res_size{};
		res_size.x = constants::g_screen_width;
		res_size.y = constants::g_screen_height;

		rex::PixelCoord look_ahead{};
		look_ahead.x = constants::g_camera_look_ahead.x;
		look_ahead.y = constants::g_camera_look_ahead.y;

		glm::vec2 zoom{};

		zoom.x = static_cast<f32>(rex::gfx::gal::instance()->back_buffer_width() / constants::g_screen_width);
		zoom.y = static_cast<f32>(rex::gfx::gal::instance()->back_buffer_height() / constants::g_screen_height);

		m_camera = rsl::make_unique<rex::gfx::Camera2D>(res_size, look_ahead, zoom);
	}

	void OverworldState::update_render_info()
	{
		rex::gfx::SceneRenderParams params{};
		params.tileset = m_active_map->blockset()->tileset();
		params.tiles_source = m_scene_blockmap->tiles();
		params.camera = m_camera.get();
		params.coord_converter = m_active_map->create_world_coord_converter();
		params.world_width_in_tiles.get() = m_scene_blockmap->width().get();

		rex::gfx::scene_renderer::instance()->update_params(params);
	}
}

#pragma once

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

#include "pokemon/old_code/game_blockmap.h"
#include "pokemon/old_code/player_character.h"
#include "pokemon/old_code/save_file.h"

#include "rex_engine/assets/map.h"
#include "rex_engine/gfx/rendering/camera_2d.h"

#include "rex_std/memory.h"

namespace pokemon
{
	// The overworld, OverworldLoop in home/overworld.asm
	// The map, player and camera get loaded the first time the overworld becomes active.
	class OverworldState : public StateTask
	{
	public:
		explicit OverworldState(GameContext& ctx);

		void build_program(FrameProgram& program) override;
		void begin() override;
		void end() override;
		GameState next_state() const override;

	private:
		SaveFile load_startup_savefile() const;

		void init_map(const SaveFile& saveFile);
		void init_player(const SaveFile& saveFile);
		void init_camera();

		void update_render_info();

	private:
		GameContext& m_ctx;

		rex::Map* m_active_map;

		// The blockmap, representing the current map and surroundings
		rsl::unique_ptr<GameBlockMap> m_scene_blockmap;
		rsl::unique_ptr<PlayerCharacter> m_player_character;

		rsl::unique_ptr<rex::gfx::Camera2D> m_camera;
	};
}

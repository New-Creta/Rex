#pragma once

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

#include "rex_std/array.h"
#include "rex_std/vector.h"

namespace pokemon
{
	// Gengar vs Nidorino, PlayIntroScene in engine/movie/intro.asm
	// followed by fading out to white and resetting the hardware for the title screen (home/init.asm)
	class FightSceneState : public StateTask
	{
	public:
		explicit FightSceneState(GameContext& ctx);
		~FightSceneState() override;

		void build_program(FrameProgram& program) override;
		void begin() override;
		void end() override;
		GameState next_state() const override;

	private:
		void start_accepting_input();
		void stop_accepting_input();

		struct AnimationStep
		{
			s8 y;
			s8 x;
		};

		// The direction IntroMoveMon moves in
		enum class MoveMon
		{
			NidorinoRight,
			GengarRight,
			GengarLeft,
		};

		void load_gengar_tilemaps();

		// IntroCopyTiles
		void intro_copy_tiles(s32 gengarPose);
		// InitIntroNidorinoOAM
		void init_intro_nidorino_oam(s32 numColumns, s32 numRows);
		// UpdateIntroNidorinoOAM
		void update_intro_nidorino_oam();

		// Add IntroMoveMon to the program
		void add_intro_move_mon(FrameProgram& program, s32 numSteps, MoveMon direction);
		// Add AnimateIntroNidorino to the program
		void add_animate_intro_nidorino(FrameProgram& program, rsl::vector<AnimationStep> animation);
		// Add GBFadeOutToWhite to the program
		void add_gb_fade_out_to_white(FrameProgram& program);

	private:
		static constexpr s32 s_num_gengar_poses = 3;
		static constexpr s32 s_gengar_pose_size = 7 * 7; // in tiles

		GameContext& m_ctx;
		rex::InputMapping* m_input_mapping;

		// The Gengar poses, 7x7 tile ids each (gfx/intro/gengar_*.tilemap)
		rsl::array<rsl::array<rex::TileID, s_gengar_pose_size>, s_num_gengar_poses> m_gengar_tilemaps;

		u8 m_base_coord_x;                   // wBaseCoordX
		u8 m_base_coord_y;                   // wBaseCoordY
		rex::TileID m_intro_nidorino_base_tile; // wIntroNidorinoBaseTile
	};
}

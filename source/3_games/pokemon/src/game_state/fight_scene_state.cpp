#include "pokemon/game_state/fight_scene_state.h"

#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/filesystem/vfs.h"

namespace pokemon
{
	namespace lcd = rex::gfx::lcd;

	namespace
	{
		constexpr rsl::string_view g_intro_scene_end_label = "PlayIntroScene.end";

		constexpr s32 g_num_nidorino_tiles = 6 * 6;
		constexpr s8 g_animation_end = 80; // ANIMATION_END

		// FadePal6 - FadePal8, home/fade.asm (rBGP, rOBP0, rOBP1)
		using rex::gfx::PaletteRegister;
		constexpr PaletteRegister g_fade_out_to_white_palettes[3][3] =
		{
			{ PaletteRegister::from_shades(2,1,0,0), PaletteRegister::from_shades(2,0,0,0), PaletteRegister::from_shades(2,1,0,0) },
			{ PaletteRegister::from_shades(1,0,0,0), PaletteRegister::from_shades(1,0,0,0), PaletteRegister::from_shades(1,0,0,0) },
			{ PaletteRegister::from_shades(0,0,0,0), PaletteRegister::from_shades(0,0,0,0), PaletteRegister::from_shades(0,0,0,0) },
		};
	}

	FightSceneState::FightSceneState(GameContext& ctx)
		: StateTask(
			[this]() { begin(); },
			[this](s32 frameIdx) { return tick(frameIdx); },
			[this]() { end(); }
		)
		, m_ctx(ctx)
		, m_program()
		, m_gengar_tilemaps()
		, m_base_coord_x(0)
		, m_base_coord_y(0)
		, m_intro_nidorino_base_tile(0)
	{

	}

	void FightSceneState::begin()
	{
		load_gengar_tilemaps();
		build_program();
	}
	GameState FightSceneState::tick(s32 /*frameIdx*/)
	{
		m_program.run_frame();

		return m_program.is_finished()
			? GameState::TitleScreen
			: GameState::Fight;
	}
	void FightSceneState::end()
	{
		m_program.clear();
	}

	void FightSceneState::load_gengar_tilemaps()
	{
		// TileIDListPointerTable: GengarIntroTiles1-3, 7x7 tiles each
		const rsl::string_view gengar_tilemaps[s_num_gengar_poses] =
		{
			"Pokemon/gfx/intro/gengar_1.tilemap",
			"Pokemon/gfx/intro/gengar_2.tilemap",
			"Pokemon/gfx/intro/gengar_3.tilemap",
		};

		for (s32 pose = 0; pose < s_num_gengar_poses; ++pose)
		{
			rex::memory::Blob content = rex::vfs::instance()->read_file(gengar_tilemaps[pose]);
			REX_ASSERT_X(content.size().size_in_bytes() == s_gengar_pose_size, "Gengar tilemap {} should be 7x7 tiles", gengar_tilemaps[pose]);

			const u8* data = reinterpret_cast<const u8*>(content.data());
			for (s32 i = 0; i < s_gengar_pose_size; ++i)
			{
				m_gengar_tilemaps[pose][i] = data[i];
			}
		}
	}

	void FightSceneState::build_program()
	{
		Hardware& hw = m_ctx.hw;
		Joypad& joypad = m_ctx.joypad;
		FrameProgram& program = m_program;

		// PlayIntroScene
		program.add_instant([this, &hw]()
			{
				m_ctx.palettes.run(SetPal::NidorinoIntro);
				const PaletteRegister palette = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
				hw.registers().rBGP = palette;
				hw.registers().rOBP0 = palette;
				hw.registers().rOBP1 = palette;
				hw.hSCX = 0;
				intro_copy_tiles(0);
				m_base_coord_x = 0;
				m_base_coord_y = 80;
				init_intro_nidorino_oam(6, 6);
			});
		add_intro_move_mon(80 / 2, MoveMon::NidorinoRight);

		const rsl::vector<AnimationStep> animation1 = { { 0, 0 }, { -2, 2 }, { -1, 2 }, { 1, 2 }, { 2, 2 } };
		const rsl::vector<AnimationStep> animation2 = { { 0, 0 }, { -2, -2 }, { -1, -2 }, { 1, -2 }, { 2, -2 } };
		const rsl::vector<AnimationStep> animation3 = { { 0, 0 }, { -12, 6 }, { -8, 6 }, { 8, 6 }, { 12, 6 } };
		const rsl::vector<AnimationStep> animation4 = { { 0, 0 }, { -8, -4 }, { -4, -4 }, { 4, -4 }, { 8, -4 } };
		const rsl::vector<AnimationStep> animation5 = { { 0, 0 }, { -8, 4 }, { -4, 4 }, { 4, 4 }, { 8, 4 } };
		const rsl::vector<AnimationStep> animation6 = { { 0, 0 }, { 2, 0 }, { 2, 0 }, { 0, 0 } };
		const rsl::vector<AnimationStep> animation7 = { { -8, -16 }, { -7, -14 }, { -6, -12 }, { -4, -10 } };

		auto set_base_tile = [this](u8 baseTile) { m_program.add_instant([this, baseTile]() { m_intro_nidorino_base_tile = baseTile; }); };
		auto copy_tiles = [this](s32 pose) { m_program.add_instant([this, pose]() { intro_copy_tiles(pose); }); };

		// hip
		set_base_tile(0);
		add_animate_intro_nidorino(animation1);
		// hop
		add_animate_intro_nidorino(animation2);
		add_check_for_user_interruption(program, joypad, 10, g_intro_scene_end_label);

		// hip
		add_animate_intro_nidorino(animation1);
		// hop
		add_animate_intro_nidorino(animation2);
		add_check_for_user_interruption(program, joypad, 30, g_intro_scene_end_label);

		// raise
		copy_tiles(1);
		add_intro_move_mon(8 / 2, MoveMon::GengarLeft);
		add_check_for_user_interruption(program, joypad, 30, g_intro_scene_end_label);

		// slash
		copy_tiles(2);
		add_intro_move_mon(16 / 2, MoveMon::GengarRight);
		// hip
		set_base_tile(g_num_nidorino_tiles);
		add_animate_intro_nidorino(animation3);
		add_check_for_user_interruption(program, joypad, 30, g_intro_scene_end_label);

		add_intro_move_mon(8 / 2, MoveMon::GengarLeft);
		copy_tiles(0);
		add_check_for_user_interruption(program, joypad, 60, g_intro_scene_end_label);

		// hip
		set_base_tile(0);
		add_animate_intro_nidorino(animation4);
		// hop
		add_animate_intro_nidorino(animation5);
		add_check_for_user_interruption(program, joypad, 20, g_intro_scene_end_label);

		set_base_tile(g_num_nidorino_tiles);
		add_animate_intro_nidorino(animation6);
		add_check_for_user_interruption(program, joypad, 30, g_intro_scene_end_label);

		// lunge
		set_base_tile(g_num_nidorino_tiles * 2);
		add_animate_intro_nidorino(animation7);

		program.add_label(g_intro_scene_end_label);

		// PlayIntro: fade out and clean up
		add_gb_fade_out_to_white();
		program.add_instant([&hw]()
			{
				hw.hSCX = 0;
				hw.hAutoBGTransferEnabled = false;
				hw.clear_sprites();
			});
		program.add_delay_frames(1);

		// home/init.asm: after PlayIntro, reset the hardware for the title screen
		program.add_instant([&hw]()
			{
				hw.disable_lcd();
				hw.clear_vram();
				hw.gb_pal_normal();
				hw.clear_sprites();
				hw.registers().rLCDC = g_lcdc_default;
			});
	}

	void FightSceneState::intro_copy_tiles(s32 gengarPose)
	{
		// IntroCopyTiles: hlcoord 13, 7, base tile id 0
		const rsl::array<u8, s_gengar_pose_size>& tilemap = m_gengar_tilemaps[gengarPose];
		for (s32 y = 0; y < 7; ++y)
		{
			for (s32 x = 0; x < 7; ++x)
			{
				*m_ctx.hw.screen_tile_id(13 + x, 7 + y) = tilemap[y * 7 + x];
			}
		}
	}

	void FightSceneState::init_intro_nidorino_oam(s32 numColumns, s32 numRows)
	{
		u8 tile = 0;
		s32 entry_idx = 0;
		for (s32 column = 0; column < numColumns; ++column)
		{
			u8 y = m_base_coord_y;
			for (s32 row = 0; row < numRows; ++row)
			{
				y += 8;
				rex::gfx::OamEntry sprite{};
				sprite.y = y;
				sprite.x = m_base_coord_x;
				sprite.tile = tile++;
				sprite.attributes = lcd::g_oam_behind_bg;
				m_ctx.hw.write_oam_entry(entry_idx++, sprite);
			}
			m_base_coord_x += 8;
		}
	}

	void FightSceneState::update_intro_nidorino_oam()
	{
		u8 tile = m_intro_nidorino_base_tile;
		for (s32 i = 0; i < g_num_nidorino_tiles; ++i)
		{
			rex::gfx::OamEntry sprite = m_ctx.hw.oam_entry(i);
			sprite.y = static_cast<u8>(sprite.y + m_base_coord_y);
			sprite.x = static_cast<u8>(sprite.x + m_base_coord_x);
			sprite.tile = tile++;
			m_ctx.hw.write_oam_entry(i, sprite);
		}
	}

	void FightSceneState::add_intro_move_mon(s32 numSteps, MoveMon direction)
	{
		// IntroMoveMon: every step moves the mon 2 pixels, followed by CheckForUserInterruption with c = 2
		m_program.add([this, numSteps, direction](s32 numFramesWaited)
			{
				if (numFramesWaited > 0 && poll_user_interruption(m_ctx.joypad))
				{
					m_program.jump(g_intro_scene_end_label);
					return StepResult::Next;
				}

				if (numFramesWaited % 2 != 0)
				{
					return StepResult::Wait;
				}

				if (numFramesWaited / 2 == numSteps)
				{
					return StepResult::Next;
				}

				Hardware& hw = m_ctx.hw;
				switch (direction)
				{
				case MoveMon::NidorinoRight:
					m_base_coord_x = 2;
					m_base_coord_y = 0;
					update_intro_nidorino_oam();
					hw.hSCX += 2;
					break;
				case MoveMon::GengarLeft:
					hw.hSCX += 2;
					break;
				case MoveMon::GengarRight:
					hw.hSCX -= 2;
					break;
				}

				return StepResult::Wait;
			});
	}

	void FightSceneState::add_animate_intro_nidorino(rsl::vector<AnimationStep> animation)
	{
		// AnimateIntroNidorino: apply every animation step, then wait 5 frames
		m_program.add([this, animation = rsl::move(animation)](s32 numFramesWaited)
			{
				if (numFramesWaited % 5 != 0)
				{
					return StepResult::Wait;
				}

				const s32 step_idx = numFramesWaited / 5;
				if (step_idx == animation.size() || animation[step_idx].y == g_animation_end)
				{
					return StepResult::Next;
				}

				m_base_coord_y = static_cast<u8>(animation[step_idx].y);
				m_base_coord_x = static_cast<u8>(animation[step_idx].x);
				update_intro_nidorino_oam();
				return StepResult::Wait;
			});
	}

	void FightSceneState::add_gb_fade_out_to_white()
	{
		for (const auto& palettes : g_fade_out_to_white_palettes)
		{
			m_program.add_instant([this, &palettes]()
				{
					m_ctx.hw.registers().rBGP = palettes[0];
					m_ctx.hw.registers().rOBP0 = palettes[1];
					m_ctx.hw.registers().rOBP1 = palettes[2];
				});
			m_program.add_delay_frames(8);
		}
	}
}

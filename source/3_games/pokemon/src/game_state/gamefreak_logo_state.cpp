#include "pokemon/game_state/gamefreak_logo_state.h"

namespace pokemon
{
	namespace lcd = rex::gfx::lcd;

	namespace
	{
		constexpr rsl::string_view g_shooting_star_interrupted_label = "PlayShootingStar.next";

		struct OamData
		{
			u8 x_tile;
			u8 y_tile;
			u8 tile;
			u8 attributes;
		};

		// dbsprite: x tile, y tile, x pixel, y pixel, tile, attributes
		void write_oam(u8* dst, const OamData& data)
		{
			dst[0] = static_cast<u8>(data.y_tile * 8);
			dst[1] = static_cast<u8>(data.x_tile * 8);
			dst[2] = data.tile;
			dst[3] = data.attributes;
		}

		// GameFreakLogoOAMData, engine/movie/splash.asm
		constexpr OamData g_game_freak_logo_oam_data[] =
		{
			{ 10,  9, 0x8d, 0 },
			{ 11,  9, 0x8e, 0 },
			{ 10, 10, 0x8f, 0 },
			{ 11, 10, 0x90, 0 },
			{ 10, 11, 0x91, 0 },
			{ 11, 11, 0x92, 0 },
			{  6, 12, 0x80, 0 },
			{  7, 12, 0x81, 0 },
			{  8, 12, 0x82, 0 },
			{  9, 12, 0x83, 0 },
			{ 10, 12, 0x93, 0 },
			{ 11, 12, 0x84, 0 },
			{ 12, 12, 0x85, 0 },
			{ 13, 12, 0x83, 0 },
			{ 14, 12, 0x81, 0 },
			{ 15, 12, 0x86, 0 },
		};

		// GameFreakShootingStarOAMData
		constexpr OamData g_game_freak_shooting_star_oam_data[] =
		{
			{ 20, 0, 0xa0, lcd::g_oam_obp1 },
			{ 21, 0, 0xa0, lcd::g_oam_obp1 | lcd::g_oam_hflip },
			{ 20, 1, 0xa1, lcd::g_oam_obp1 },
			{ 21, 1, 0xa1, lcd::g_oam_obp1 | lcd::g_oam_hflip },
		};

		// SmallStarsOAM
		constexpr OamData g_small_stars_oam = { 0, 0, 0xa2, lcd::g_oam_behind_bg | lcd::g_oam_obp1 };

		// SmallStarsWave*Coords, Y and X of the 4 stars of each wave. Empty waves have no stars.
		struct SmallStarsWave
		{
			bool is_empty;
			u8 coords[4][2];
		};
		constexpr SmallStarsWave g_small_stars_waves[] =
		{
			{ false, { { 0x68, 0x30 }, { 0x68, 0x40 }, { 0x68, 0x58 }, { 0x68, 0x78 } } },
			{ false, { { 0x68, 0x38 }, { 0x68, 0x48 }, { 0x68, 0x60 }, { 0x68, 0x70 } } },
			{ false, { { 0x68, 0x34 }, { 0x68, 0x4C }, { 0x68, 0x54 }, { 0x68, 0x64 } } },
			{ false, { { 0x68, 0x3C }, { 0x68, 0x5C }, { 0x68, 0x6C }, { 0x68, 0x74 } } },
			{ true, {} },
			{ true, {} },
		};
	}

	GamefreakLogoState::GamefreakLogoState(GameContext& ctx)
		: StateTask(
			[this]() { begin(); },
			[this](s32 frameIdx) { return tick(frameIdx); },
			[this]() { end(); }
		)
		, m_ctx(ctx)
		, m_program()
		, m_move_down_small_stars_oam_count(0)
	{

	}

	void GamefreakLogoState::begin()
	{
		build_program();
	}
	GameState GamefreakLogoState::tick(s32 /*frameIdx*/)
	{
		m_program.run_frame();

		return m_program.is_finished()
			? GameState::Fight
			: GameState::GamefreakLogo;
	}
	void GamefreakLogoState::end()
	{
		m_program.clear();
	}

	void GamefreakLogoState::build_program()
	{
		Hardware& hw = m_ctx.hw;
		Joypad& joypad = m_ctx.joypad;
		FrameProgram& program = m_program;

		// AnimateShootingStar
		program.add_instant([this]() { load_shooting_star_graphics(); });

		// Move the big star down and left across the screen.
		program.add([this, &hw](s32 numFramesWaited)
			{
				if (numFramesWaited > 0)
				{
					if (poll_user_interruption(m_ctx.joypad))
					{
						m_program.jump(g_shooting_star_interrupted_label);
						return StepResult::Next;
					}

					if (hw.wShadowOAM[0] == 160)
					{
						return StepResult::Next;
					}
				}

				for (s32 i = 0; i < 4; ++i)
				{
					u8* sprite = hw.shadow_oam_sprite(i);
					sprite[0] += 4;
					sprite[1] -= 4;
				}
				return StepResult::Wait;
			});

		// Clear big star OAM.
		program.add_instant([&hw]()
			{
				for (s32 i = 0; i < 4; ++i)
				{
					*hw.shadow_oam_sprite(i) = 160;
				}
			});

		// Make Gamefreak logo flash.
		for (s32 i = 0; i < 3; ++i)
		{
			program.add_instant([&hw]()
				{
					// rrc [hl] twice
					hw.rOBP0 = static_cast<u8>((hw.rOBP0 >> 2) | (hw.rOBP0 << 6));
				});
			add_check_for_user_interruption(program, joypad, 10, g_shooting_star_interrupted_label);
		}

		// Copy 24 instances of the small stars OAM data.
		// Note that their coordinates put them off-screen.
		program.add_instant([this, &hw]()
			{
				for (s32 i = 0; i < 24; ++i)
				{
					write_oam(hw.shadow_oam_sprite(i), g_small_stars_oam);
				}
				m_move_down_small_stars_oam_count = 0;
			});

		// Animate the small stars falling from the Gamefreak logo.
		for (const SmallStarsWave& wave : g_small_stars_waves)
		{
			// introduce new wave of 4 small stars OAM entries
			program.add_instant([this, &hw, &wave]()
				{
					if (wave.is_empty)
					{
						return;
					}

					for (s32 i = 0; i < 4; ++i)
					{
						u8* sprite = hw.shadow_oam_sprite(20 + i);
						sprite[0] = wave.coords[i][0];
						sprite[1] = wave.coords[i][1];
					}

					if (m_move_down_small_stars_oam_count != 24)
					{
						m_move_down_small_stars_oam_count += 6; // should be 4, but the extra 2 aren't visible on screen
					}
				});

			// MoveDownSmallStars
			for (s32 i = 0; i < 8; ++i)
			{
				program.add_instant([this]() { move_down_small_stars(); });
				add_check_for_user_interruption(program, joypad, 3, g_shooting_star_interrupted_label);
			}

			// shift the existing OAM entries down to make room for the next wave
			program.add_instant([&hw]()
				{
					for (s32 i = 0; i < 0x50; ++i)
					{
						hw.wShadowOAM[i] = hw.wShadowOAM[i + 4 * lcd::g_num_bytes_per_oam_entry];
					}
				});
		}

		// PlayShootingStar: skip the delay if the user interrupted the animation
		program.add_delay_frames(40);
		program.add_label(g_shooting_star_interrupted_label);

		program.add_instant([&hw]()
			{
				// IntroClearMiddleOfScreen: clear the area between the black bars
				for (s32 i = 0; i < constants::g_screen_width_in_tiles * 10; ++i)
				{
					hw.coord(0, 4)[i] = 0;
				}
				hw.clear_sprites();
			});
		add_delay3(program);
	}

	void GamefreakLogoState::load_shooting_star_graphics()
	{
		Hardware& hw = m_ctx.hw;

		hw.rOBP0 = 0xf9;
		hw.rOBP1 = 0xa4;

		// MoveAnimationTiles1 tile 3 (star, top left quadrant) and tile 19 (star, bottom left quadrant)
		rsl::vector<u8> move_animation_tiles = m_ctx.gfx.load("Pokemon/gfx/battle/move_anim_1.png");
		hw.copy_video_data(vram::vChars1 + tiles(0x20), move_animation_tiles.data() + tiles(3), tiles(1));
		hw.copy_video_data(vram::vChars1 + tiles(0x21), move_animation_tiles.data() + tiles(19), tiles(1));
		m_ctx.gfx.load_into_vram(hw, vram::vChars1 + tiles(0x22), "Pokemon/gfx/splash/falling_star.png");

		constexpr s32 num_logo_sprites = sizeof(g_game_freak_logo_oam_data) / sizeof(g_game_freak_logo_oam_data[0]);
		for (s32 i = 0; i < num_logo_sprites; ++i)
		{
			write_oam(hw.shadow_oam_sprite(24 + i), g_game_freak_logo_oam_data[i]);
		}

		constexpr s32 num_star_sprites = sizeof(g_game_freak_shooting_star_oam_data) / sizeof(g_game_freak_shooting_star_oam_data[0]);
		for (s32 i = 0; i < num_star_sprites; ++i)
		{
			write_oam(hw.shadow_oam_sprite(i), g_game_freak_shooting_star_oam_data[i]);
		}
	}

	void GamefreakLogoState::move_down_small_stars()
	{
		Hardware& hw = m_ctx.hw;

		// Move the stars down, starting from wShadowOAMSprite23 going backwards
		for (s32 i = 0; i < m_move_down_small_stars_oam_count; ++i)
		{
			++*hw.shadow_oam_sprite(23 - i);
		}

		// Toggle the palette so that the lower star in the small stars tile blinks in and out.
		hw.rOBP1 ^= 0b10100000;
	}
}

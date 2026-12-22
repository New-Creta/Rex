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
		rex::gfx::OamEntry to_oam_entry(const OamData& data)
		{
			rex::gfx::OamEntry entry{};
			entry.y = static_cast<u8>(data.y_tile * 8);
			entry.x = static_cast<u8>(data.x_tile * 8);
			entry.tile = data.tile;
			entry.attributes = data.attributes;
			return entry;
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

					if (hw.oam_entry(0).y == 160)
					{
						return StepResult::Next;
					}
				}

				for (s32 i = 0; i < 4; ++i)
				{
					hw.move_oam_entry(i, -4, 4);
				}
				return StepResult::Wait;
			});

		// Clear big star OAM.
		program.add_instant([&hw]()
			{
				for (s32 i = 0; i < 4; ++i)
				{
					hw.write_oam_entry_y(i, 160);
				}
			});

		// Make Gamefreak logo flash.
		for (s32 i = 0; i < 3; ++i)
		{
			program.add_instant([&hw]()
				{
					// rrc [hl] twice: rotates the register 2 bits to the right.
					// Every colour index takes the shade colour index + 1 had, colour index 3 takes the shade colour index 0 had
					const rex::gfx::PaletteRegister old_palette = hw.registers().rOBP0;
					hw.registers().rOBP0 = rex::gfx::PaletteRegister::from_shades(old_palette.color0_shade, old_palette.color3_shade, old_palette.color2_shade, old_palette.color1_shade);
				});
			add_check_for_user_interruption(program, joypad, 10, g_shooting_star_interrupted_label);
		}

		// Copy 24 instances of the small stars OAM data.
		// Note that their coordinates put them off-screen.
		program.add_instant([this, &hw]()
			{
				for (s32 i = 0; i < 24; ++i)
				{
					hw.write_oam_entry(i, to_oam_entry(g_small_stars_oam));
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
						hw.write_oam_entry_position(20 + i, wave.coords[i][1], wave.coords[i][0]);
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
			// the original copies $50 bytes, which is 20 entries, 4 entries further down
			program.add_instant([&hw]()
				{
					hw.copy_oam_entries(0, 4, 20);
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
					hw.screen_tile_id(0, 4)[i] = 0;
				}
				hw.clear_sprites();
			});
		add_delay3(program);
	}

	void GamefreakLogoState::load_shooting_star_graphics()
	{
		Hardware& hw = m_ctx.hw;

		// $f9 and $a4 in the original
		hw.registers().rOBP0 = rex::gfx::PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light);
		hw.registers().rOBP1 = rex::gfx::PaletteRegister::from_shades(constants::g_shade_dark, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);

		// MoveAnimationTiles1 tile 3 (star, top left quadrant) and tile 19 (star, bottom left quadrant)
		rsl::vector<u8> move_animation_tiles = m_ctx.gfx.load("Pokemon/gfx/battle/move_anim_1.png");
		hw.copy_tile_data(vram::vChars1 + tiles_to_bytes(0x20), move_animation_tiles.data() + tiles_to_bytes(3), tiles_to_bytes(1));
		hw.copy_tile_data(vram::vChars1 + tiles_to_bytes(0x21), move_animation_tiles.data() + tiles_to_bytes(19), tiles_to_bytes(1));
		m_ctx.gfx.load_into_vram(hw, vram::vChars1 + tiles_to_bytes(0x22), "Pokemon/gfx/splash/falling_star.png");

		constexpr s32 num_logo_sprites = sizeof(g_game_freak_logo_oam_data) / sizeof(g_game_freak_logo_oam_data[0]);
		for (s32 i = 0; i < num_logo_sprites; ++i)
		{
			hw.write_oam_entry(24 + i, to_oam_entry(g_game_freak_logo_oam_data[i]));
		}

		constexpr s32 num_star_sprites = sizeof(g_game_freak_shooting_star_oam_data) / sizeof(g_game_freak_shooting_star_oam_data[0]);
		for (s32 i = 0; i < num_star_sprites; ++i)
		{
			hw.write_oam_entry(i, to_oam_entry(g_game_freak_shooting_star_oam_data[i]));
		}
	}

	void GamefreakLogoState::move_down_small_stars()
	{
		Hardware& hw = m_ctx.hw;

		// Move the stars down, starting from wShadowOAMSprite23 going backwards
		for (s32 i = 0; i < m_move_down_small_stars_oam_count; ++i)
		{
			hw.move_oam_entry(23 - i, 0, 1);
		}

		// Toggle the palette so that the lower star in the small stars tile blinks in and out.
		// The original xors the register with %10100000, flipping the high bit of colour index 3 and colour index 2's shades
		hw.registers().rOBP1.color3_shade ^= 0b10;
		hw.registers().rOBP1.color2_shade ^= 0b10;
	}
}

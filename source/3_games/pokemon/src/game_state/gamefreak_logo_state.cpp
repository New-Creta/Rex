#include "pokemon/game_state/gamefreak_logo_state.h"

#include "rex_engine/engine/asset_db.h"
#include "rex_engine/input/active_input_mappings.h"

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
			rex::TileID tile;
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
		, m_input_mapping(rex::asset_db::instance()->load<rex::InputMapping>("Pokemon/inputs/intro.json"))
		, m_move_down_small_stars_oam_count(0)
	{

	}

	GamefreakLogoState::~GamefreakLogoState()
	{
		stop_accepting_input();
	}

	void GamefreakLogoState::begin()
	{
		start_accepting_input();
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
		stop_accepting_input();
		m_program.clear();
	}

	void GamefreakLogoState::start_accepting_input()
	{
		rex::active_input_mappings::instance()->add("intro", m_input_mapping);
	}
	void GamefreakLogoState::stop_accepting_input()
	{
		rex::active_input_mappings::instance()->remove(m_input_mapping);
	}

	void GamefreakLogoState::build_program()
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		ScreenTileMap& screen_tile_map = m_ctx.screen_tile_map;
		FrameProgram& program = m_program;

		// AnimateShootingStar, engine/movie/splash.asm
		//
		// How the screen is drawn
		// -----------------------
		// The background is what the black borders state left: black bars on rows 0-3 and 14-17, blank tile 0 in between.
		// Which bg map the background is drawn from isn't fixed, rLCDC picks it (LcdControlRegister::bg_tile_map_1).
		// The black borders state set rLCDC to draw the background from vBGMap1 and turned the window off (LcdControlRegister::window_enable),
		// so the background comes from vBGMap1 here, which is also where transfer_bg_map copies the tile map to.
		// Everything that moves in this state is a sprite, nothing scrolls:
		// - the Game Freak logo and text: 16 sprites, OAM entries 24-39, using sprite palette 0 (rOBP0)
		// - the big shooting star: 4 sprites (2x2 tiles), OAM entries 0-3, using sprite palette 1 (rOBP1)
		// - the small falling stars: up to 24 sprites, OAM entries 0-23 once the big star is gone, also using rOBP1
		// A sprite's OAM position is its screen position plus (8, 16), so a sprite at OAM y 160 is right below the screen.
		//
		// The program runs step by step, every frame running steps until one waits (see FrameProgram).
		// Pressing Start or A (or Up+Select+B) at any of the checks skips the rest of the animation, jumping to g_shooting_star_interrupted_label.

		// Step: load the star tiles, set the sprite palettes and put the logo and the big star into OAM.
		// The big star starts at the top right, just above the screen
		program.add_instant([this]() { load_shooting_star_graphics(); });

		// Step: move the big star down and left across the screen.
		// Every frame its 4 sprites move 4 pixels left and 4 pixels down, until the star is below the bottom of the screen (OAM y 160).
		// That takes 40 frames, the star crosses the screen diagonally from the top right to the bottom left, passing over the logo.
		// The first frame only moves it, every frame after that first checks whether the user wants to skip
		program.add([this, &lcd](s32 numFramesWaited)
			{
				if (numFramesWaited > 0)
				{
					if (is_interrupted_by_user(m_ctx.input, *m_input_mapping))
					{
						m_program.jump(g_shooting_star_interrupted_label);
						return StepResult::Next;
					}

					if (lcd.oam_entry(0).y == 160)
					{
						return StepResult::Next;
					}
				}

				for (s32 i = 0; i < 4; ++i)
				{
					lcd.translate_oam_entry(i, -4, 4);
				}
				return StepResult::Wait;
			});

		// Step: clear big star OAM. Its sprites are put at OAM y 160, below the screen, so none of them is visible
		program.add_instant([&lcd]()
			{
				for (s32 i = 0; i < 4; ++i)
				{
					lcd.write_oam_entry_y(i, 160);
				}
			});

		// Make Gamefreak logo flash, 3 times.
		// The logo's sprites use rOBP0, so changing which shade each colour index of rOBP0 has recolours the whole logo at once.
		for (s32 i = 0; i < 3; ++i)
		{
			// Step: shift the shades of rOBP0 by one colour index
			program.add_instant([&lcd]()
				{
					// rrc [hl] twice: rotates the register 2 bits to the right.
					// Every colour index takes the shade colour index + 1 had, colour index 3 takes the shade colour index 0 had
					rex::gfx::LcdRegisters registers = lcd.registers();
					const rex::gfx::PaletteRegister old_palette = registers.obj_palette0;
					registers.obj_palette0 = rex::gfx::PaletteRegister::from_shades(old_palette.color0_shade, old_palette.color3_shade, old_palette.color2_shade, old_palette.color1_shade);
					lcd.set_registers(registers);
				});
			// Step: show the logo in these colours for 10 frames, or skip ahead if the user presses Start or A
			add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 10, g_shooting_star_interrupted_label);
		}

		// Step: copy 24 instances of the small stars OAM data into OAM entries 0-23.
		// Note that their coordinates put them off-screen: OAM (0, 0) is 8 pixels left of and 16 pixels above the screen.
		// They're drawn behind the background (g_oam_behind_bg): background pixels that aren't colour index 0 cover them.
		// No star moves until a wave puts it on the screen
		program.add_instant([this, &lcd]()
			{
				for (s32 i = 0; i < 24; ++i)
				{
					lcd.write_oam_entry(i, to_oam_entry(g_small_stars_oam));
				}
				m_move_down_small_stars_oam_count = 0;
			});

		// Animate the small stars falling from the Gamefreak logo.
		// The stars come in 6 waves (g_small_stars_waves), the last 2 waves are empty, they only give the stars already falling more time.
		// A new wave always goes into OAM entries 20-23. After a wave has fallen for a while, all entries are shifted 4 entries down (to 0-19),
		// which makes room in entries 20-23 for the next wave. The stars of the oldest wave, in entries 0-3, are overwritten and disappear.
		for (const SmallStarsWave& wave : g_small_stars_waves)
		{
			// Step: introduce new wave of 4 small stars OAM entries, right below the logo (OAM y 0x68, screen line 88).
			// Also start moving 6 more entries, the ones of this wave plus 2 more, at most 24
			program.add_instant([this, &lcd, &wave]()
				{
					if (wave.is_empty)
					{
						return;
					}

					for (s32 i = 0; i < 4; ++i)
					{
						lcd.write_oam_entry_position(20 + i, wave.coords[i][1], wave.coords[i][0]);
					}

					if (m_move_down_small_stars_oam_count != 24)
					{
						m_move_down_small_stars_oam_count += 6; // should be 4, but the extra 2 aren't visible on screen
					}
				});

			// MoveDownSmallStars: 8 times, every 3 frames
			for (s32 i = 0; i < 8; ++i)
			{
				// Step: move the falling stars down 1 pixel, and make the lower star of every star sprite blink by toggling 2 shades of rOBP1
				program.add_instant([this]() { move_down_small_stars(); });
				// Step: wait 3 frames, or skip ahead if the user presses Start or A
				add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 3, g_shooting_star_interrupted_label);
			}

			// Step: shift the existing OAM entries down to make room for the next wave.
			// the original copies $50 bytes, which is 20 entries, 4 entries further down.
			// Entries 20-23 keep what they had, until the next wave overwrites them
			program.add_instant([&lcd]()
				{
					lcd.copy_oam_entries(0, 4, 20);
				});
		}

		// PlayShootingStar: skip the delay if the user interrupted the animation
		// Step: show the logo and the stars for another 40 frames
		program.add_delay_frames(40);
		program.add_label(g_shooting_star_interrupted_label);

		// Step: clear the screen for the fight scene, leaving only the black bars
		program.add_instant([&lcd, &screen_tile_map]()
			{
				// IntroClearMiddleOfScreen: clear the area between the black bars, rows 4-13, to tile 0.
				// The black bars are in the tile map as well, so copying the whole tile map leaves them as they are
				for (s32 i = 0; i < constants::g_screen_width_in_tiles * 10; ++i)
				{
					screen_tile_map.screen_tile_id(0, 4)[i] = 0;
				}
				screen_tile_map.transfer_bg_map();
				// The logo and all stars, whatever is still left of them
				lcd.clear_sprites();
			});
		// The Delay3 the original does after clearing the middle of the screen, kept so the timing matches
		add_delay3(program);
	}

	void GamefreakLogoState::load_shooting_star_graphics()
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;

		// $f9 and $a4 in the original
		rex::gfx::LcdRegisters registers = lcd.registers();
		registers.obj_palette0 = rex::gfx::PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light);
		registers.obj_palette1 = rex::gfx::PaletteRegister::from_shades(constants::g_shade_dark, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
		lcd.set_registers(registers);

		// MoveAnimationTiles1 tile 3 (star, top left quadrant) and tile 19 (star, bottom left quadrant)
		rsl::vector<u8> move_animation_tiles = m_ctx.gfx.load("Pokemon/gfx/battle/move_anim_1.png");
		lcd.write_tile_data(vram::vChars1 + tiles_to_bytes(0x20), move_animation_tiles.data() + tiles_to_bytes(3), tiles_to_bytes(1));
		lcd.write_tile_data(vram::vChars1 + tiles_to_bytes(0x21), move_animation_tiles.data() + tiles_to_bytes(19), tiles_to_bytes(1));
		m_ctx.gfx.load_into_vram(lcd, vram::vChars1 + tiles_to_bytes(0x22), "Pokemon/gfx/splash/falling_star.png");

		constexpr s32 num_logo_sprites = sizeof(g_game_freak_logo_oam_data) / sizeof(g_game_freak_logo_oam_data[0]);
		for (s32 i = 0; i < num_logo_sprites; ++i)
		{
			lcd.write_oam_entry(24 + i, to_oam_entry(g_game_freak_logo_oam_data[i]));
		}

		constexpr s32 num_star_sprites = sizeof(g_game_freak_shooting_star_oam_data) / sizeof(g_game_freak_shooting_star_oam_data[0]);
		for (s32 i = 0; i < num_star_sprites; ++i)
		{
			lcd.write_oam_entry(i, to_oam_entry(g_game_freak_shooting_star_oam_data[i]));
		}
	}

	void GamefreakLogoState::move_down_small_stars()
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;

		// Move the stars down, starting from wShadowOAMSprite23 going backwards
		for (s32 i = 0; i < m_move_down_small_stars_oam_count; ++i)
		{
			lcd.translate_oam_entry(23 - i, 0, 1);
		}

		// Toggle the palette so that the lower star in the small stars tile blinks in and out.
		// The original xors the register with %10100000, flipping the high bit of colour index 3 and colour index 2's shades
		rex::gfx::LcdRegisters registers = lcd.registers();
		registers.obj_palette1.color3_shade ^= 0b10;
		registers.obj_palette1.color2_shade ^= 0b10;
		lcd.set_registers(registers);
	}
}

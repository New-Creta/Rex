#include "pokemon/game_state/fight_scene_state.h"
#include "pokemon/system/home_routines.h"

#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/engine/asset_db.h"
#include "rex_engine/filesystem/vfs.h"
#include "rex_engine/input/active_input_mappings.h"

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
		, m_input_mapping(rex::asset_db::instance()->load<rex::InputMapping>("Pokemon/inputs/intro.json"))
		, m_gengar_tilemaps()
		, m_base_coord_x(0)
		, m_base_coord_y(0)
		, m_intro_nidorino_base_tile(0)
	{

	}

	FightSceneState::~FightSceneState()
	{
		stop_accepting_input();
	}

	void FightSceneState::begin()
	{
		start_accepting_input();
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
		stop_accepting_input();
		m_program.clear();
	}

	void FightSceneState::start_accepting_input()
	{
		rex::active_input_mappings::instance()->add("intro", m_input_mapping);
	}
	void FightSceneState::stop_accepting_input()
	{
		rex::active_input_mappings::instance()->remove(m_input_mapping);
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

			const rex::TileID* data = reinterpret_cast<const rex::TileID*>(content.data());
			for (s32 i = 0; i < s_gengar_pose_size; ++i)
			{
				m_gengar_tilemaps[pose][i] = data[i];
			}
		}
	}

	void FightSceneState::build_program()
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		FrameProgram& program = m_program;

		// PlayIntroScene, engine/movie/intro.asm
		//
		// How the screen is drawn
		// -----------------------
		// - Gengar is part of the background: its 7x7 tile ids are put on rows 7-13, columns 13-19 of the tile map (intro_copy_tiles).
		//   Gengar moves by scrolling the background sideways (hSCX), and changes pose by putting other tile ids there.
		//   The black bars on rows 0-3 and 14-17 are in the background as well, but they span the whole width, so scrolling sideways doesn't show.
		// - Nidorino is 36 sprites (6x6 tiles), OAM entries 0-35. It moves by moving its sprites, and changes pose
		//   by pointing them at other tiles: its 3 pictures are 36 tiles each, from tile 0, 36 and 72 (m_intro_nidorino_base_tile).
		//   Its sprites are drawn behind the background (g_oam_behind_bg): background pixels that aren't colour index 0, like Gengar and the black bars, cover them.
		// Which bg map the background is drawn from isn't fixed, rLCDC picks it (LcdControlRegister::bg_tile_map_1).
		// The black borders state set rLCDC to draw the background from vBGMap1 and turned the window off (LcdControlRegister::window_enable),
		// so the background comes from vBGMap1 here, which is also where transfer_bg_map copies the tile map to.
		//
		// The program runs step by step, every frame running steps until one waits (see FrameProgram).
		// Pressing Start or A (or Up+Select+B) while the mons move or at any of the checks skips to the end of the scene (g_intro_scene_end_label).
		// Moves (IntroMoveMon) are 2 pixels every 2 frames, animations (AnimateIntroNidorino) apply one change in position every 5 frames.
		// In an animation every entry is (y, x), added to the position of all of Nidorino's sprites. Negative y moves up, negative x moves left.

		// Step: set up the scene.
		program.add_instant([this, &lcd]()
			{
				// The Super Game Boy colours of the scene, and the normal shades for the background and both sprite palettes
				m_ctx.palettes.run(SetPal::NidorinoIntro);
				const PaletteRegister palette = PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
				rex::gfx::LcdRegisters registers = lcd.registers();
				registers.bg_palette = palette;
				registers.obj_palette0 = palette;
				registers.obj_palette1 = palette;
				lcd.set_registers(registers);
				// Start unscrolled: Gengar (columns 13-19, pixels 104-159) is at the right of the screen
				lcd.set_bg_scroll_x(0);
				// Gengar in its first pose
				intro_copy_tiles(0);
				// Nidorino at the left edge of the screen: its left column at OAM x 0 (8 pixels left of the screen), its top row at OAM y 88 (screen line 72)
				m_base_coord_x = 0;
				m_base_coord_y = 80;
				init_intro_nidorino_oam(6, 6);
			});
		// Step: the mons move past each other. 40 times: Nidorino moves 2 pixels right and the background scrolls 2 pixels,
		// which moves Gengar 2 pixels left. After 80 pixels Gengar is on the left of the screen and Nidorino on the right
		add_intro_move_mon(80 / 2, MoveMon::NidorinoRight);

		const rsl::vector<AnimationStep> animation1 = { { 0, 0 }, { -2, 2 }, { -1, 2 }, { 1, 2 }, { 2, 2 } };
		const rsl::vector<AnimationStep> animation2 = { { 0, 0 }, { -2, -2 }, { -1, -2 }, { 1, -2 }, { 2, -2 } };
		const rsl::vector<AnimationStep> animation3 = { { 0, 0 }, { -12, 6 }, { -8, 6 }, { 8, 6 }, { 12, 6 } };
		const rsl::vector<AnimationStep> animation4 = { { 0, 0 }, { -8, -4 }, { -4, -4 }, { 4, -4 }, { 8, -4 } };
		const rsl::vector<AnimationStep> animation5 = { { 0, 0 }, { -8, 4 }, { -4, 4 }, { 4, 4 }, { 8, 4 } };
		const rsl::vector<AnimationStep> animation6 = { { 0, 0 }, { 2, 0 }, { 2, 0 }, { 0, 0 } };
		const rsl::vector<AnimationStep> animation7 = { { -8, -16 }, { -7, -14 }, { -6, -12 }, { -4, -10 } };

		// Step (set_base_tile): pick which of Nidorino's 3 pictures its sprites show from the next update on
		auto set_base_tile = [this](rex::TileID baseTile) { m_program.add_instant([this, baseTile]() { m_intro_nidorino_base_tile = baseTile; }); };
		// Step (copy_tiles): put one of Gengar's 3 poses into the background
		auto copy_tiles = [this](s32 pose) { m_program.add_instant([this, pose]() { intro_copy_tiles(pose); }); };

		// Nidorino's first picture
		set_base_tile(0);
		// Step, hip: a small hop to the right, 3 pixels up and back down while moving 8 pixels right
		add_animate_intro_nidorino(animation1);
		// Step, hop: the same hop back to the left
		add_animate_intro_nidorino(animation2);
		// Step: wait 10 frames, or skip to the end if the user presses Start or A
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 10, g_intro_scene_end_label);

		// Step, hip: hop right again
		add_animate_intro_nidorino(animation1);
		// Step, hop: and back left
		add_animate_intro_nidorino(animation2);
		// Step: wait 30 frames, or skip to the end
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 30, g_intro_scene_end_label);

		// raise
		// Step: Gengar's second pose, raising its arm
		copy_tiles(1);
		// Step: Gengar moves 8 pixels left, away from Nidorino, by scrolling the background
		add_intro_move_mon(8 / 2, MoveMon::GengarLeft);
		// Step: wait 30 frames, or skip to the end
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 30, g_intro_scene_end_label);

		// slash
		// Step: Gengar's third pose, slashing
		copy_tiles(2);
		// Step: Gengar moves 16 pixels right, towards Nidorino
		add_intro_move_mon(16 / 2, MoveMon::GengarRight);
		// Nidorino's second picture
		set_base_tile(g_num_nidorino_tiles);
		// Step, hip: Nidorino jumps away from the slash, 20 pixels up and back down while moving 24 pixels right
		add_animate_intro_nidorino(animation3);
		// Step: wait 30 frames, or skip to the end
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 30, g_intro_scene_end_label);

		// Step: Gengar moves 8 pixels back left
		add_intro_move_mon(8 / 2, MoveMon::GengarLeft);
		// Step: Gengar back in its first pose
		copy_tiles(0);
		// Step: wait 60 frames, or skip to the end
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 60, g_intro_scene_end_label);

		// Nidorino's first picture
		set_base_tile(0);
		// Step, hip: a hop to the left, 12 pixels up and back down while moving 16 pixels left
		add_animate_intro_nidorino(animation4);
		// Step, hop: the same hop back to the right
		add_animate_intro_nidorino(animation5);
		// Step: wait 20 frames, or skip to the end
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 20, g_intro_scene_end_label);

		// Nidorino's second picture
		set_base_tile(g_num_nidorino_tiles);
		// Step: Nidorino crouches, moving 4 pixels down
		add_animate_intro_nidorino(animation6);
		// Step: wait 30 frames, or skip to the end
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 30, g_intro_scene_end_label);

		// lunge
		// Nidorino's third picture
		set_base_tile(g_num_nidorino_tiles * 2);
		// Step: Nidorino leaps at Gengar, 25 pixels up while moving 52 pixels left.
		// Unlike the other animations this one doesn't start with (0, 0), it starts moving right away
		add_animate_intro_nidorino(animation7);

		program.add_label(g_intro_scene_end_label);

		// PlayIntro: fade out and clean up
		// Steps: GBFadeOutToWhite, 3 palettes that make every shade lighter, 8 frames each, ending all white
		add_gb_fade_out_to_white();
		// Step: undo the sideways scroll and remove Nidorino's sprites
		program.add_instant([&lcd]()
			{
				lcd.set_bg_scroll_x(0);
				lcd.clear_sprites();
			});
		// Step: wait a frame (PlayIntro's DelayFrame)
		program.add_delay_frames(1);

		// home/init.asm: after PlayIntro, reset the hardware for the title screen
		// Step: the screen is white, empty everything for the title screen
		program.add_instant([&lcd]()
			{
				// The original turns the LCD off because it can't clear video memory while the LCD is drawing.
				// Setting rLCDC below turns it back on in this same step, so here it has no visible effect
				lcd.disable_lcd();
				// All tile data and both bg maps to 0
				lcd.clear_vram();
				// Normal shades again, nothing shows because video memory is empty
				use_gb_pal_normal(lcd);
				lcd.clear_sprites();
				// Undo what the black borders state changed: the background is drawn from vBGMap0 again,
				// the window from vBGMap1 and the window is turned back on. The title screen relies on this
				rex::gfx::LcdRegisters registers = lcd.registers();
				registers.lcdc = g_lcdc_default;
				lcd.set_registers(registers);
			});
	}

	void FightSceneState::intro_copy_tiles(s32 gengarPose)
	{
		// IntroCopyTiles: hlcoord 13, 7, base tile id 0
		const rsl::array<rex::TileID, s_gengar_pose_size>& tilemap = m_gengar_tilemaps[gengarPose];
		for (s32 y = 0; y < 7; ++y)
		{
			for (s32 x = 0; x < 7; ++x)
			{
				*m_ctx.screen_tile_map.screen_tile_id(13 + x, 7 + y) = tilemap[y * 7 + x];
			}
		}
		m_ctx.screen_tile_map.transfer_bg_map();
	}

	void FightSceneState::init_intro_nidorino_oam(s32 numColumns, s32 numRows)
	{
		rex::TileID tile = 0;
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
				m_ctx.lcd.write_oam_entry(entry_idx++, sprite);
			}
			m_base_coord_x += 8;
		}
	}

	void FightSceneState::update_intro_nidorino_oam()
	{
		rex::TileID tile = m_intro_nidorino_base_tile;
		for (s32 i = 0; i < g_num_nidorino_tiles; ++i)
		{
			rex::gfx::OamEntry sprite = m_ctx.lcd.oam_entry(i);
			sprite.y = static_cast<u8>(sprite.y + m_base_coord_y);
			sprite.x = static_cast<u8>(sprite.x + m_base_coord_x);
			sprite.tile = tile++;
			m_ctx.lcd.write_oam_entry(i, sprite);
		}
	}

	void FightSceneState::add_intro_move_mon(s32 numSteps, MoveMon direction)
	{
		// IntroMoveMon: every step moves the mon 2 pixels, followed by CheckForUserInterruption with c = 2
		m_program.add([this, numSteps, direction](s32 numFramesWaited)
			{
				if (numFramesWaited > 0 && is_interrupted_by_user(m_ctx.input, *m_input_mapping))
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

				rex::gfx::Lcd& lcd = m_ctx.lcd;
				switch (direction)
				{
				case MoveMon::NidorinoRight:
					m_base_coord_x = 2;
					m_base_coord_y = 0;
					update_intro_nidorino_oam();
					lcd.scroll_bg_x(2);
					break;
				case MoveMon::GengarLeft:
					lcd.scroll_bg_x(2);
					break;
				case MoveMon::GengarRight:
					lcd.scroll_bg_x(-2);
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
					rex::gfx::LcdRegisters registers = m_ctx.lcd.registers();
					registers.bg_palette = palettes[0];
					registers.obj_palette0 = palettes[1];
					registers.obj_palette1 = palettes[2];
					m_ctx.lcd.set_registers(registers);
				});
			m_program.add_delay_frames(8);
		}
	}
}

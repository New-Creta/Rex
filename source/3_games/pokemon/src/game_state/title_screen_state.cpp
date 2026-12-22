#include "pokemon/game_state/title_screen_state.h"

#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/filesystem/path.h"
#include "rex_engine/text_processing/json.h"

#include "rex_std/chrono.h"

namespace pokemon
{
	namespace lcd = rex::gfx::lcd;

	namespace
	{
		constexpr rsl::string_view g_title_loop_label = "DisplayTitleScreen.awaitUserInterruptionLoop";
		constexpr rsl::string_view g_title_finished_label = "DisplayTitleScreen.finishedWaiting";
		constexpr rsl::string_view g_pick_new_mon_label = "TitleScreenPickNewMon";

		// TitleScreenPokemonLogoYScrolls: y scroll amount, number of times to scroll
		constexpr s8 g_pokemon_logo_y_scrolls[][2] =
		{
			{ -4, 16 },
			{  3,  4 },
			{ -3,  4 },
			{  2,  2 },
			{ -2,  2 },
			{  1,  2 },
			{ -1,  2 },
		};

		// .tileScreenCopyrightTiles: ©'95.'96.'98 GAME FREAK inc.
		constexpr u8 g_title_screen_copyright_tiles[] = { 0x41,0x42,0x43,0x42,0x44,0x42,0x45,0x46,0x47,0x48,0x49,0x4A,0x4B,0x4C,0x4D,0x4E };

		// VersionOnTitleScreenText: "Red Version"
		constexpr u8 g_version_on_title_screen_text[] = { 0x60,0x61,0x7F,0x65,0x66,0x67,0x68,0x69 };

		// engine/movie/title2.asm, every entry is speed (high nibble) and duration (low nibble), terminated by 0
		constexpr u8 g_title_scroll_wait_ball[] = { 0x05, 0x05, 0 };
		constexpr u8 g_title_scroll_in[] = { 0xa2, 0x94, 0x84, 0x63, 0x52, 0x31, 0x11, 0 };
		constexpr u8 g_title_scroll_out[] = { 0x12, 0x22, 0x32, 0x42, 0x52, 0x62, 0x83, 0x93, 0 };

		// TitleBallYTable: OBJ y-positions for the Poke Ball held by Red in the title screen.
		constexpr u8 g_title_ball_y_table[] = { 0, 0x71, 0x6f, 0x6e, 0x6d, 0x6c, 0x6d, 0x6e, 0x6f, 0x71, 0x74, 0 };

		// The title ball is the 11th sprite of the player character
		constexpr s32 g_title_ball_sprite = 10;
		constexpr s32 g_front_pic_size = 7; // in tiles
	}

	TitleScreenState::TitleScreenState(GameContext& ctx)
		: StateTask(
			[this]() { begin(); },
			[this](s32 frameIdx) { return tick(frameIdx); },
			[this]() { end(); }
		)
		, m_ctx(ctx)
		, m_program()
		, m_title_mon(0)
		, m_random_state(static_cast<u32>(rsl::chrono::steady_clock::now().time_since_epoch().count()) | 1)
	{

	}

	void TitleScreenState::begin()
	{
		load_title_mons();
		build_program();
	}
	GameState TitleScreenState::tick(s32 /*frameIdx*/)
	{
		m_program.run_frame();

		return m_program.is_finished()
			? GameState::StartMenu
			: GameState::TitleScreen;
	}
	void TitleScreenState::end()
	{
		m_program.clear();

		// Release the title mons, they're not needed outside of the title screen
		rsl::vector<rsl::string>().swap(m_title_mons);
		rsl::vector<rsl::string>().swap(m_starters);
		rsl::string().swap(m_front_pic_dir);
	}

	void TitleScreenState::load_title_mons()
	{
		rex::json::json title_mons = rex::json::read_from_file("Pokemon/title_mons.json");
		for (const rex::json::json& mon : title_mons["mons"])
		{
			m_title_mons.emplace_back(mon.get<rsl::string_view>());
		}
		for (const rex::json::json& mon : title_mons["starters"])
		{
			m_starters.emplace_back(mon.get<rsl::string_view>());
		}
		m_front_pic_dir.assign(title_mons["front_pic_dir"].get<rsl::string_view>());

		REX_ASSERT_X(m_title_mons.size() == 16, "The title screen picks a mon with Random & $f, so it needs exactly 16 mons");
	}

	void TitleScreenState::build_program()
	{
		Hardware& hw = m_ctx.hw;
		Joypad& joypad = m_ctx.joypad;
		FrameProgram& program = m_program;

		// DisplayTitleScreen
		program.add_instant([&hw]()
			{
				hw.gb_pal_white_out();
				hw.hAutoBGTransferEnabled = true;
				hw.hSCX = 0;
				hw.hSCY = 0x40;
				hw.hWY = 0x90;
				hw.clear_screen();
			});
		add_delay3(program);
		program.add_instant([this, &hw]()
			{
				const GfxLibrary& gfx = m_ctx.gfx;

				hw.disable_lcd();

				// LoadFontTilePatterns
				gfx.load_into_vram(hw, vram::vFont, "Pokemon/gfx/font/font.png");
				// NintendoCopyrightLogoGraphics, 5 tiles
				rsl::vector<u8> copyright = gfx.load("Pokemon/gfx/splash/copyright.png");
				hw.copy_tile_data(vram::vTitleLogo2 + tiles_to_bytes(16), copyright.data(), tiles_to_bytes(5));
				// GameFreakLogoGraphics, 9 tiles
				gfx.load_into_vram(hw, vram::vTitleLogo2 + tiles_to_bytes(16 + 5), "Pokemon/gfx/title/gamefreak_inc.png");
				// PokemonLogoGraphics, the first $60 tiles go into vTitleLogo, the next $10 tiles into vTitleLogo2
				rsl::vector<u8> pokemon_logo = gfx.load("Pokemon/gfx/title/pokemon_logo.png");
				hw.copy_tile_data(vram::vTitleLogo, pokemon_logo.data(), tiles_to_bytes(0x60));
				hw.copy_tile_data(vram::vTitleLogo2, pokemon_logo.data() + tiles_to_bytes(0x60), tiles_to_bytes(0x10));
				// Version_GFX
				gfx.load_into_vram(hw, vram::vChars2 + tiles_to_bytes(0x60), "Pokemon/gfx/title/red_version.png");

				// ClearBothBGMaps
				hw.clear_bg_map(vram::vBGMap0);
				hw.clear_bg_map(vram::vBGMap1);

				// place tiles for pokemon logo (except for the last row)
				u8 tile = 0x80;
				for (s32 row = 0; row < 6; ++row)
				{
					for (s32 col = 0; col < 0x10; ++col)
					{
						*hw.screen_tile_id(2 + col, 1 + row) = tile++;
					}
				}

				// place tiles for the last row of the pokemon logo
				tile = 0x31;
				for (s32 col = 0; col < 0x10; ++col)
				{
					*hw.screen_tile_id(2 + col, 7) = tile++;
				}

				draw_player_character();

				// put a pokeball in the player's hand
				hw.write_oam_entry_y(g_title_ball_sprite, 0x74);

				// place tiles for title screen copyright
				for (s32 i = 0; i < static_cast<s32>(sizeof(g_title_screen_copyright_tiles)); ++i)
				{
					*hw.screen_tile_id(2 + i, 17) = g_title_screen_copyright_tiles[i];
				}

				hw.save_screen_tiles_to_buffer2();
				hw.load_screen_tiles_from_buffer2();
				hw.enable_lcd();

				// which Pokemon to show first on the title screen
				m_title_mon = 0;
				load_title_mon_sprite();

				title_screen_copy_tile_map_to_vram(vram::vBGMap0 + 0x300);
			});
		add_delay3(program);
		program.add_instant([this, &hw]()
			{
				hw.save_screen_tiles_to_buffer1();
				hw.hWY = 0x40;
				hw.load_screen_tiles_from_buffer2();
				title_screen_copy_tile_map_to_vram(vram::vBGMap0);
			});
		add_delay3(program);
		program.add_instant([this, &hw]()
			{
				m_ctx.palettes.run(SetPal::TitleScreen);
				hw.gb_pal_normal();
				hw.registers().rOBP0 = rex::gfx::PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
			});

		// make pokemon logo bounce up and down
		program.add([&hw](s32 numFramesWaited)
			{
				// .ScrollTitleScreenPokemonLogo: wait a frame, then scroll
				if (numFramesWaited == 0)
				{
					return StepResult::Wait;
				}

				s32 frame = numFramesWaited - 1;
				for (const auto& scroll : g_pokemon_logo_y_scrolls)
				{
					if (frame < scroll[1])
					{
						hw.hSCY = static_cast<u8>(hw.hSCY + scroll[0]);
						return StepResult::Wait;
					}
					frame -= scroll[1];
				}

				return StepResult::Next;
			});

		program.add_instant([&hw]() { hw.load_screen_tiles_from_buffer1(); });
		program.add_delay_frames(36);

		// scroll game version in from the right
		program.add_instant([this, &hw]()
			{
				print_game_version_on_title_screen();
				hw.hWY = lcd::g_screen_height_px;
			});
		program.add([&hw](s32 numFramesWaited)
			{
				const u8 scx = static_cast<u8>(144 + numFramesWaited * 4);
				hw.write_scx_at_line(64, scx);
				hw.write_scx_at_line(80, 0);
				return static_cast<u8>(scx + 4) == 0 ? StepResult::Next : StepResult::Wait;
			});

		program.add_instant([this]() { title_screen_copy_tile_map_to_vram(vram::vBGMap1); });
		add_delay3(program);
		program.add_instant([this, &hw]()
			{
				hw.load_screen_tiles_from_buffer2();
				print_game_version_on_title_screen();
			});
		add_delay3(program);

		// Keep scrolling in new mons indefinitely until the user performs input.
		program.add_label(g_title_loop_label);
		add_check_for_user_interruption(program, joypad, 200, g_title_finished_label);

		// TitleScreenScrollInMon
		add_title_scroll(title_scroll_frames(g_title_scroll_out, 0x00, false));
		program.add_instant([&hw]() { hw.hWY = 0; });
		add_check_for_user_interruption(program, joypad, 1, g_title_finished_label);

		// TitleScreenAnimateBallIfStarterOut
		program.add([this](s32)
			{
				if (!is_starter(m_title_mon))
				{
					// skip the ball animation
					m_program.jump(g_pick_new_mon_label);
				}
				return StepResult::Next;
			});
		add_title_scroll(title_scroll_frames(g_title_scroll_wait_ball, 0x00, true));

		// TitleScreenPickNewMon
		program.add_label(g_pick_new_mon_label);
		program.add_instant([this]() { title_screen_copy_tile_map_to_vram(vram::vBGMap0); });
		add_delay3(program);
		program.add_instant([this, &hw]()
			{
				pick_new_title_mon();
				load_title_mon_sprite();
				hw.hWY = 0x90;
			});
		add_title_scroll(title_scroll_frames(g_title_scroll_in, 0x88, false));
		program.add_instant([this]() { m_program.jump(g_title_loop_label); });

		// .finishedWaiting
		program.add_label(g_title_finished_label);
		// GBPalWhiteOutWithDelay3
		program.add_instant([&hw]() { hw.gb_pal_white_out(); });
		add_delay3(program);
		program.add_instant([&hw]()
			{
				hw.clear_sprites();
				hw.hWY = 0;
				hw.hAutoBGTransferEnabled = true;
				hw.clear_screen();
			});
		add_delay3(program);
		program.add_instant([this]() { title_screen_copy_tile_map_to_vram(vram::vBGMap0); });
		add_delay3(program);
		program.add_instant([this]() { title_screen_copy_tile_map_to_vram(vram::vBGMap1); });
		add_delay3(program);
		add_delay3(program);

		// The main menu takes over from here
		program.add_instant([&hw]() { hw.load_gb_pal(); });
	}

	void TitleScreenState::load_title_mon_sprite()
	{
		Hardware& hw = m_ctx.hw;

		// LoadFrontSpriteByMonIndex: the pic is placed in a 7x7 tile buffer, bottom aligned and horizontally centered
		rsl::string path(rex::path::join(m_front_pic_dir, m_title_mons[m_title_mon]));
		path += ".png";

		s32 width = 0;
		s32 height = 0;
		rsl::vector<u8> pic = m_ctx.gfx.load(path, &width, &height);
		REX_ASSERT_X(width <= g_front_pic_size && height <= g_front_pic_size, "Front pic {} is bigger than 7x7 tiles", path);

		// LoadUncompressedSpriteData: horizontal center rounded up, vertical aligned to the bottom
		const s32 x_offset = (8 - width) / 2;
		const s32 y_offset = g_front_pic_size - height;

		// The buffer stores its tiles column by column
		rsl::vector<u8> buffer;
		buffer.resize(tiles_to_bytes(g_front_pic_size * g_front_pic_size), 0);
		for (s32 y = 0; y < height; ++y)
		{
			for (s32 x = 0; x < width; ++x)
			{
				const u8* src = pic.data() + tiles_to_bytes(y * width + x);
				u8* dst = buffer.data() + tiles_to_bytes((x + x_offset) * g_front_pic_size + (y + y_offset));
				for (s32 i = 0; i < lcd::g_num_bytes_per_tile; ++i)
				{
					dst[i] = src[i];
				}
			}
		}
		hw.copy_tile_data(vram::vFrontPic, buffer.data(), buffer.size());

		// CopyUncompressedPicToHL: hlcoord 5, 10, tile ids placed column by column, starting from 0
		u8 tile = 0;
		for (s32 x = 0; x < g_front_pic_size; ++x)
		{
			for (s32 y = 0; y < g_front_pic_size; ++y)
			{
				*hw.screen_tile_id(5 + x, 10 + y) = tile++;
			}
		}
	}

	void TitleScreenState::draw_player_character()
	{
		Hardware& hw = m_ctx.hw;

		m_ctx.gfx.load_into_vram(hw, vram::vSprites, "Pokemon/gfx/title/player.png");
		hw.clear_sprites();

		// The original only writes the Y, X and tile, the attributes stay 0 as clear_sprites left them
		u8 tile = 0;
		u8 y = 0x60;
		s32 entry_idx = 0;
		for (s32 row = 0; row < 7; ++row)
		{
			u8 x = 0x5a;
			for (s32 col = 0; col < 5; ++col)
			{
				rex::gfx::OamEntry sprite{};
				sprite.y = y;
				sprite.x = x;
				sprite.tile = tile++;
				hw.write_oam_entry(entry_idx++, sprite);
				x += 8;
			}
			y += 8;
		}
	}

	void TitleScreenState::print_game_version_on_title_screen()
	{
		for (s32 i = 0; i < static_cast<s32>(sizeof(g_version_on_title_screen_text)); ++i)
		{
			*m_ctx.hw.screen_tile_id(7 + i, 8) = g_version_on_title_screen_text[i];
		}
	}

	void TitleScreenState::title_screen_copy_tile_map_to_vram(u16 offset)
	{
		m_ctx.hw.hAutoBGTransferDest = offset;
	}

	void TitleScreenState::pick_new_title_mon()
	{
		// Keep looping until a mon different from the current one is picked.
		s32 new_mon = m_title_mon;
		while (new_mon == m_title_mon)
		{
			new_mon = random() & 0xf;
		}
		m_title_mon = new_mon;
	}

	bool TitleScreenState::is_starter(s32 titleMonIdx) const
	{
		for (const rsl::string& starter : m_starters)
		{
			if (starter == m_title_mons[titleMonIdx])
			{
				return true;
			}
		}
		return false;
	}

	void TitleScreenState::add_title_scroll(rsl::vector<TitleScrollFrame> frames)
	{
		// Every frame: scroll the scanlines showing the title mon, then restore the scroll for the rest of the screen
		m_program.add([this, frames = rsl::move(frames)](s32 numFramesWaited)
			{
				const TitleScrollFrame& frame = frames[numFramesWaited];
				m_ctx.hw.write_scx_at_line(0x48, frame.scx);
				m_ctx.hw.write_scx_at_line(0x88, 0);

				if (frame.ball_y != 0)
				{
					m_ctx.hw.write_oam_entry_y(g_title_ball_sprite, frame.ball_y);
				}

				return numFramesWaited + 1 == frames.size() ? StepResult::Next : StepResult::Wait;
			});
	}

	rsl::vector<TitleScreenState::TitleScrollFrame> TitleScreenState::title_scroll_frames(const u8* table, u8 startScx, bool animateBall) const
	{
		// _TitleScroll
		rsl::vector<TitleScrollFrame> frames;
		u8 scx = startScx;
		s32 ball_idx = animateBall ? 1 : 0;
		for (const u8* entry = table; *entry != 0; ++entry)
		{
			const u8 speed = *entry >> 4;
			const u8 duration = *entry & 0xf;
			for (s32 i = 0; i < duration; ++i)
			{
				TitleScrollFrame frame{};
				frame.scx = scx;
				scx = static_cast<u8>(scx + speed);

				// GetTitleBallY
				frame.ball_y = g_title_ball_y_table[ball_idx];
				if (frame.ball_y != 0)
				{
					++ball_idx;
				}

				frames.push_back(frame);
			}
		}
		return frames;
	}

	u8 TitleScreenState::random()
	{
		// xorshift32
		m_random_state ^= m_random_state << 13;
		m_random_state ^= m_random_state >> 17;
		m_random_state ^= m_random_state << 5;
		return static_cast<u8>(m_random_state);
	}
}

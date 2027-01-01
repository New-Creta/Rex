#include "pokemon/game_state/title_screen_state.h"
#include "pokemon/system/home_routines.h"

#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/engine/asset_db.h"
#include "rex_engine/filesystem/path.h"
#include "rex_engine/input/active_input_mappings.h"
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
		constexpr rex::TileID g_title_screen_copyright_tiles[] = { 0x41,0x42,0x43,0x42,0x44,0x42,0x45,0x46,0x47,0x48,0x49,0x4A,0x4B,0x4C,0x4D,0x4E };

		// VersionOnTitleScreenText: "Red Version"
		constexpr rex::TileID g_version_on_title_screen_text[] = { 0x60,0x61,0x7F,0x65,0x66,0x67,0x68,0x69 };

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
		, m_input_mapping(rex::asset_db::instance()->load<rex::InputMapping>("Pokemon/inputs/intro.json"))
		, m_title_mon(0)
		, m_random_state(static_cast<u32>(rsl::chrono::steady_clock::now().time_since_epoch().count()) | 1)
	{

	}

	TitleScreenState::~TitleScreenState()
	{
		stop_accepting_input();
	}

	void TitleScreenState::begin()
	{
		start_accepting_input();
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
		stop_accepting_input();
		m_program.clear();

		// Release the title mons, they're not needed outside of the title screen
		rsl::vector<rsl::string>().swap(m_title_mons);
		rsl::vector<rsl::string>().swap(m_starters);
		rsl::string().swap(m_front_pic_dir);
	}

	void TitleScreenState::start_accepting_input()
	{
		rex::active_input_mappings::instance()->add("intro", m_input_mapping);
	}
	void TitleScreenState::stop_accepting_input()
	{
		rex::active_input_mappings::instance()->remove(m_input_mapping);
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
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		ScreenTileMap& screen_tile_map = m_ctx.screen_tile_map;
		FrameProgram& program = m_program;

		// DisplayTitleScreen, engine/movie/title.asm
		//
		// How the title screen is drawn
		// -----------------------------
		// The Game Boy draws 3 things: the background, the window and sprites.
		// - The background is a 256x256 pixel picture (32x32 tiles) whose tile ids are in a bg map.
		//   The screen shows a 160x144 slice of it, hSCX and hSCY pick which slice. Scrolling moves everything in it at once.
		//   Scrolling can also be changed for a range of scanlines only (write_scx_at_line), that moves just those lines sideways.
		// - The window is a second picture, with its tile ids in a bg map as well. It covers the screen from line hWY down to the bottom,
		//   always starting with its own row 0 at line hWY, and scrolling doesn't move it. 144 or more hides it (hide_window).
		// - Sprites are drawn on top of both. The player character and the Poké Ball in their hand are sprites, so they never scroll.
		//
		// Which bg map the background and the window are drawn from isn't fixed, rLCDC picks them:
		// LcdControlRegister::bg_tile_map_1 for the background and LcdControlRegister::window_tile_map_1 for the window, each choosing vBGMap0 or vBGMap1.
		// The title screen runs with g_lcdc_default (the fight scene sets it before the title screen starts) and never changes those bits,
		// so here the background is drawn from vBGMap0 and the window from vBGMap1. Every mention of vBGMap0 and vBGMap1
		// as "the background" and "the window" below relies on that.
		//
		// The title screen moves parts of the screen by scrolling the background: the logo bounces, the version slides in,
		// the mon slides out and a new one slides in. Whatever shouldn't move at that moment is shown through the window instead.
		//
		// The game builds the screen in its tile map (see ScreenTileMap::screen_tile_id) and copies it into a bg map with transfer_bg_map.
		// The screen in the tile map is laid out as:
		//   row 1-7:   the Pokémon logo
		//   row 8:     "Red Version", printed later
		//   row 10-16: the mon, 7x7 tiles at column 5
		//   row 17:    the copyright
		// The tile map is saved into 2 backups and restored from them to switch between versions of the screen:
		//   buffer 2: the screen without the mon
		//   buffer 1: the screen with the mon
		//
		// The program runs step by step, every frame running steps until one waits (see FrameProgram).
		// Every add_delay3 is the Delay3 the original does after copying the tile map, kept so the timing matches.

		// Step: get ready to build the title screen.
		program.add_instant([&lcd, &screen_tile_map]()
			{
				// Make every shade white, so nothing is visible while the title screen gets built
				use_gb_pal_white_out(lcd);

				// The fight scene scrolled the background sideways, start unscrolled.
				// The version text scrolls in later by changing rSCX on its scanlines only, starting from this
				lcd.set_bg_scroll_x(0);

				// Start with the background scrolled 64 pixels down. The logo is drawn on rows 1-7 of the screen (pixels 8-63),
				// scrolled 64 pixels down it sits just above the top of the screen. The bounce further down
				// scrolls it by -64 in total (see g_pokemon_logo_y_scrolls), which drops the logo in from the top
				lcd.set_bg_scroll_y(0x40);

				// Keep the window off the screen while the title screen is built, its bg map (vBGMap1) doesn't hold anything to show yet
				lcd.hide_window();

				// Start the screen empty, and copy the empty screen into the bg map that was copied into last
				screen_tile_map.clear_screen();
			});
		// ClearScreen's Delay3
		add_delay3(program);
		// Step: load the graphics and build the whole title screen.
		program.add_instant([this, &lcd, &screen_tile_map]()
			{
				const GfxLibrary& gfx = m_ctx.gfx;

				// The original turns the LCD off because it can't write this much video memory while the LCD is drawing.
				// It's turned back on further down in this same step, so here it has no visible effect
				lcd.disable_lcd();

				// Load the tile data. Background tile ids 0x80-0xFF are tiles in vChars1, tile ids 0x00-0x7F tiles in vChars2.
				// LoadFontTilePatterns: the font into vChars1, most of it gets overwritten by the logo below like in the original
				gfx.load_into_vram(lcd, vram::vFont, "Pokemon/gfx/font/font.png");
				// NintendoCopyrightLogoGraphics, 5 tiles: the "©'95.'96.'98" part of the copyright, tile ids 0x41-0x45
				rsl::vector<u8> copyright = gfx.load("Pokemon/gfx/splash/copyright.png");
				lcd.write_tile_data(vram::vTitleLogo2 + tiles_to_bytes(16), copyright.data(), tiles_to_bytes(5));
				// GameFreakLogoGraphics, 9 tiles: the "GAME FREAK inc." part of the copyright, tile ids 0x46-0x4E
				gfx.load_into_vram(lcd, vram::vTitleLogo2 + tiles_to_bytes(16 + 5), "Pokemon/gfx/title/gamefreak_inc.png");
				// PokemonLogoGraphics, the first $60 tiles go into vTitleLogo (tile ids 0x80-0xDF), the next $10 tiles into vTitleLogo2 (tile ids 0x31-0x40)
				rsl::vector<u8> pokemon_logo = gfx.load("Pokemon/gfx/title/pokemon_logo.png");
				lcd.write_tile_data(vram::vTitleLogo, pokemon_logo.data(), tiles_to_bytes(0x60));
				lcd.write_tile_data(vram::vTitleLogo2, pokemon_logo.data() + tiles_to_bytes(0x60), tiles_to_bytes(0x10));
				// Version_GFX: "Red Version", tile ids 0x60 onwards
				gfx.load_into_vram(lcd, vram::vChars2 + tiles_to_bytes(0x60), "Pokemon/gfx/title/red_version.png");

				// ClearBothBGMaps: both bg maps start out empty, whatever the previous screen left in them is gone
				clear_bg_map(lcd, vram::vBGMap0);
				clear_bg_map(lcd, vram::vBGMap1);

				// Build the screen in the tile map, see the layout at the top.
				// place tiles for pokemon logo (except for the last row): rows 1-6, 16 tiles wide from column 2
				rex::TileID tile = 0x80;
				for (s32 row = 0; row < 6; ++row)
				{
					for (s32 col = 0; col < 0x10; ++col)
					{
						*screen_tile_map.screen_tile_id(2 + col, 1 + row) = tile++;
					}
				}

				// place tiles for the last row of the pokemon logo: row 7, its tiles are the ones in vTitleLogo2
				tile = 0x31;
				for (s32 col = 0; col < 0x10; ++col)
				{
					*screen_tile_map.screen_tile_id(2 + col, 7) = tile++;
				}

				// The player character is 35 sprites (5x7), they aren't part of the tile map so they don't scroll with the background
				draw_player_character();

				// put a pokeball in the player's hand: the 11th sprite is the ball, move it to its resting position
				lcd.write_oam_entry_y(g_title_ball_sprite, 0x74);

				// place tiles for title screen copyright: row 17, from column 2
				for (s32 i = 0; i < static_cast<s32>(sizeof(g_title_screen_copyright_tiles)); ++i)
				{
					*screen_tile_map.screen_tile_id(2 + i, 17) = g_title_screen_copyright_tiles[i];
				}

				// Buffer 2 is the screen without the mon. Loading it straight back changes nothing, the original does the same
				screen_tile_map.save_tilemap_to_backup2();
				screen_tile_map.load_tilemap_to_backup2();
				lcd.enable_lcd();

				// which Pokemon to show first on the title screen: the first mon of the list.
				// Loads its picture into vFrontPic and puts its tile ids on rows 10-16 of the tile map
				m_title_mon = 0;
				load_title_mon_sprite();

				// Put the bottom of the screen (rows 8-17: the mon and the copyright) into the window's tile map, so it stays still while the logo bounces.
				// The screen is copied to row 24 of vBGMap0 (0x300 = 24 rows of 32 tiles). Rows 0-7 fill vBGMap0's last 8 rows,
				// rows 8-17 run on past its end into vBGMap1, landing on its rows 0-9.
				// What ends up in vBGMap0's last rows never shows: the palette is still white while the window is hidden,
				// and afterwards the background is never scrolled far enough for those rows to reach the part above the window
				title_screen_copy_tile_map_to_vram(vram::vBGMap0 + 0x300);
			});
		add_delay3(program);

		// Step: split the screen into the logo (background) and the bottom half (window), for the bounce.
		program.add_instant([this, &lcd, &screen_tile_map]()
			{
				// Buffer 1 is the screen with the mon
				screen_tile_map.save_tilemap_to_backup1();

				// Show the window from line 64 (row 8) down. It shows vBGMap1's rows 0-9, the bottom of the screen copied above,
				// which now stays where it is while the background scrolls for the bounce. Only the top 64 lines show the background
				lcd.set_window_y(0x40);

				// The background gets the screen without the mon (saved before the mon was loaded), its bottom is covered by the window
				screen_tile_map.load_tilemap_to_backup2();
				title_screen_copy_tile_map_to_vram(vram::vBGMap0);
			});
		add_delay3(program);

		// Step: make the screen visible.
		program.add_instant([this, &lcd]()
			{
				// The Super Game Boy colours of the title screen
				m_ctx.palettes.run(SetPal::TitleScreen);
				// Undo the white out, the background gets its normal shades. The logo is still above the top of the screen,
				// so what shows up is the bottom half through the window, with the empty background above it
				use_gb_pal_normal(lcd);
				// Sprites (the player character) get the normal shades, %11100100 in the original
				rex::gfx::LcdRegisters registers = lcd.registers();
				registers.obj_palette0 = rex::gfx::PaletteRegister::from_shades(constants::g_shade_black, constants::g_shade_dark, constants::g_shade_light, constants::g_shade_white);
				lcd.set_registers(registers);
			});

		// Step: make pokemon logo bounce up and down.
		// Every frame the background scrolls by the next amount in g_pokemon_logo_y_scrolls. Scrolling by a negative amount moves the picture down:
		// -4 for 16 frames drops the logo 64 pixels into place, then it bounces up and back down 3 times, by 12, 4 and 2 pixels.
		// The amounts add up to -64, so the background ends unscrolled. The window doesn't scroll, so only the logo moves
		program.add([&lcd](s32 numFramesWaited)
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
						lcd.scroll_bg_y(scroll[0]);
						return StepResult::Wait;
					}
					frame -= scroll[1];
				}

				return StepResult::Next;
			});

		// Step: the bounce is done and the background is back at scroll 0. Give the background the whole screen including the mon.
		// Its bottom half is still covered by the window, which shows the same thing, so nothing changes on the screen
		program.add_instant([&screen_tile_map]()
			{
				screen_tile_map.load_tilemap_to_backup1();
				screen_tile_map.transfer_bg_map();
			});
		// Step: show the screen as it is for 36 frames
		program.add_delay_frames(36);

		// Step: get ready to scroll the game version in from the right.
		program.add_instant([this, &lcd, &screen_tile_map]()
			{
				// "Red Version" on row 8, into the background
				print_game_version_on_title_screen();
				screen_tile_map.transfer_bg_map();

				// The version is on row 8, which the window covers. It scrolls in by changing rSCX for its lines only,
				// which moves the background but not the window, so the window has to go. The background holds the whole screen by now
				lcd.hide_window();
			});
		// Step: scroll game version in from the right.
		// Lines 64-79 (rows 8 and 9, the version) are drawn with rSCX starting at 144, the rest of the screen with rSCX 0.
		// At 144 the version (columns 7-14, pixels 56-119) is drawn at 56 - 144 = -88, which wraps around to 168: just right of the screen.
		// Every frame rSCX goes up by 4, which moves the version 4 pixels to the left. Once rSCX wraps around to 0
		// the version is where it was printed. From then on no step changes rSCX for its lines, so it stays there
		program.add([&lcd](s32 numFramesWaited)
			{
				const u8 scx = static_cast<u8>(144 + numFramesWaited * 4);
				lcd.write_scx_at_line(64, scx);
				lcd.write_scx_at_line(80, 0);
				return static_cast<u8>(scx + 4) == 0 ? StepResult::Next : StepResult::Wait;
			});

		// Step: get the window ready to cover the screen while the mon gets replaced later on (TitleScreenScrollInMon),
		// by giving it the screen without the mon, but with the version.
		// The window is hidden, so none of this is visible.
		// First the tile map is copied into vBGMap1 as it is (with the mon), like the original does when it switches the destination to vBGMap1
		program.add_instant([this]() { title_screen_copy_tile_map_to_vram(vram::vBGMap1); });
		add_delay3(program);
		// Then the screen without the mon replaces it. This also leaves the tile map without the mon, which TitleScreenPickNewMon relies on
		program.add_instant([this, &screen_tile_map]()
			{
				screen_tile_map.load_tilemap_to_backup2();
				print_game_version_on_title_screen();
				screen_tile_map.transfer_bg_map();
			});
		add_delay3(program);

		// .awaitUserInterruptionLoop: keep scrolling in new mons indefinitely until the user performs input.
		// At this point the background shows the whole title screen with the mon, and the window is hidden.
		program.add_label(g_title_loop_label);
		// Step: show the screen for 200 frames, or stop the title screen as soon as the user presses Start or A (or Up+Select+B)
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 200, g_title_finished_label);

		// TitleScreenScrollInMon
		// Step: slide the mon out to the left. Lines 72-135 (rows 9-16, the mon) are drawn with an increasing rSCX,
		// which moves them further left every frame, faster and faster (g_title_scroll_out). The rest of the screen doesn't move
		add_title_scroll(title_scroll_frames(g_title_scroll_out, 0x00, false));
		// Step: cover the whole screen with the window, which shows the screen without the mon.
		// Once the slide stops, nothing changes rSCX for the mon's lines any more, so without the window the mon would pop back to its place.
		// The window also keeps the new mon out of sight while it's loaded into the background
		program.add_instant([&lcd]() { lcd.set_window_y(0); });
		// Step: wait a frame, or stop the title screen if the user presses Start or A
		add_check_for_user_interruption(program, m_ctx.input, *m_input_mapping, 1, g_title_finished_label);

		// TitleScreenAnimateBallIfStarterOut
		// Step: only when the mon that just slid out is one of the starters, the player character tosses the ball in their hand
		program.add([this](s32)
			{
				if (!is_starter(m_title_mon))
				{
					// skip the ball animation
					m_program.jump(g_pick_new_mon_label);
				}
				return StepResult::Next;
			});
		// Step: toss the ball. For 10 frames the ball sprite moves up and back down (g_title_ball_y_table).
		// The ball is a sprite, so it shows on top of the window. The scroll speed is 0, so nothing scrolls
		add_title_scroll(title_scroll_frames(g_title_scroll_wait_ball, 0x00, true));

		// TitleScreenPickNewMon
		program.add_label(g_pick_new_mon_label);
		// Step: copy the tile map, which is the screen without the mon, into the background. This removes the old mon from the background.
		// The window covers the screen, so this isn't visible
		program.add_instant([this]() { title_screen_copy_tile_map_to_vram(vram::vBGMap0); });
		add_delay3(program);
		// Step: put a new mon in the background and uncover it.
		program.add_instant([this, &lcd, &screen_tile_map]()
			{
				// A random mon, different from the one that just slid out.
				// Its picture goes into vFrontPic, replacing the old one, and its tile ids onto rows 10-16 of the tile map.
				// The window's screen has no mon tile ids, so the new picture doesn't show up through the window
				pick_new_title_mon();
				load_title_mon_sprite();
				screen_tile_map.transfer_bg_map();

				// The background has the new mon, take the window away so it can slide in.
				// The slide below starts in this same frame, so the mon never shows up in its place before sliding in
				lcd.hide_window();
			});
		// Step: slide the new mon in from the right. The mon's lines start at rSCX 0x88 (136), which draws the mon (pixels 40-95)
		// at 160-215, just right of the screen. rSCX goes up every frame, slower and slower (g_title_scroll_in), by 120 in total,
		// so it ends at 256, which wraps around to 0: the mon is back in its place
		add_title_scroll(title_scroll_frames(g_title_scroll_in, 0x88, false));
		// Step: the screen looks like it did at the start of the loop again, with a different mon
		program.add_instant([this]() { m_program.jump(g_title_loop_label); });

		// .finishedWaiting: the user pressed Start or A, leave the title screen.
		// The original plays the mon's cry here first, that's not ported yet
		program.add_label(g_title_finished_label);
		// Step: GBPalWhiteOutWithDelay3, make every shade white so what follows isn't visible
		program.add_instant([&lcd]() { use_gb_pal_white_out(lcd); });
		add_delay3(program);
		// Step: clear the screen for the main menu.
		program.add_instant([&lcd, &screen_tile_map]()
			{
				// The player character's sprites
				lcd.clear_sprites();
				// The window covers the whole screen from now on. The main menu that's drawn next gets copied into vBGMap1
				// (the last copy below makes it the destination). With rLCDC as it is, that's the window's bg map, so the menu shows up through the window
				lcd.set_window_y(0);
				// Empty the tile map, and copy it into the bg map that was copied into last.
				// That's vBGMap0 if a new mon was picked, vBGMap1 if the user pressed a button before that. Both get emptied below anyway
				screen_tile_map.clear_screen();
			});
		add_delay3(program);
		// Step: copy the empty screen into both bg maps, the background and the window are both empty now.
		// Copying into vBGMap1 last leaves it as the bg map transfer_bg_map copies into for the main menu
		program.add_instant([this]() { title_screen_copy_tile_map_to_vram(vram::vBGMap0); });
		add_delay3(program);
		program.add_instant([this]() { title_screen_copy_tile_map_to_vram(vram::vBGMap1); });
		add_delay3(program);
		// The Delay3 the original does on top of the one after TitleScreenCopyTileMapToVRAM
		add_delay3(program);

		// Step: undo the white out. The main menu takes over from here
		program.add_instant([&lcd]() { use_gb_pal_default(lcd); });
	}

	void TitleScreenState::load_title_mon_sprite()
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;
		ScreenTileMap& screen_tile_map = m_ctx.screen_tile_map;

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
		lcd.write_tile_data(vram::vFrontPic, buffer.data(), buffer.size());

		// CopyUncompressedPicToHL: hlcoord 5, 10, tile ids placed column by column, starting from 0
		rex::TileID tile = 0;
		for (s32 x = 0; x < g_front_pic_size; ++x)
		{
			for (s32 y = 0; y < g_front_pic_size; ++y)
			{
				*screen_tile_map.screen_tile_id(5 + x, 10 + y) = tile++;
			}
		}
	}

	void TitleScreenState::draw_player_character()
	{
		rex::gfx::Lcd& lcd = m_ctx.lcd;

		m_ctx.gfx.load_into_vram(lcd, vram::vSprites, "Pokemon/gfx/title/player.png");
		lcd.clear_sprites();

		// The original only writes the Y, X and tile, the attributes stay 0 as clear_sprites left them
		rex::TileID tile = 0;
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
				lcd.write_oam_entry(entry_idx++, sprite);
				x += 8;
			}
			y += 8;
		}
	}

	void TitleScreenState::print_game_version_on_title_screen()
	{
		for (s32 i = 0; i < static_cast<s32>(sizeof(g_version_on_title_screen_text)); ++i)
		{
			*m_ctx.screen_tile_map.screen_tile_id(7 + i, 8) = g_version_on_title_screen_text[i];
		}
	}

	void TitleScreenState::title_screen_copy_tile_map_to_vram(u16 dstOffsetInVram)
	{
		// The original only sets the destination and lets VBlank copy the tile map there, here it's copied right away
		m_ctx.screen_tile_map.set_bg_map_transfer_dest(dstOffsetInVram);
		m_ctx.screen_tile_map.transfer_bg_map();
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
				m_ctx.lcd.write_scx_at_line(0x48, frame.scx);
				m_ctx.lcd.write_scx_at_line(0x88, 0);

				if (frame.ball_y != 0)
				{
					m_ctx.lcd.write_oam_entry_y(g_title_ball_sprite, frame.ball_y);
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

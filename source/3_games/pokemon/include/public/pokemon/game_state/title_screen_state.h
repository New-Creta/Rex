#pragma once

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

#include "rex_std/string.h"
#include "rex_std/vector.h"

namespace pokemon
{
	// The title screen: the bouncing Pokemon logo, the version sliding in and Pokemon scrolling in and out
	// Port of DisplayTitleScreen in engine/movie/title.asm and engine/movie/title2.asm
	class TitleScreenState : public StateTask
	{
	public:
		explicit TitleScreenState(GameContext& ctx);
		~TitleScreenState() override;

		void build_program(FrameProgram& program) override;
		void begin() override;
		void end() override;
		GameState next_state() const override;

	private:
		void start_accepting_input();
		void stop_accepting_input();

		struct TitleScrollFrame
		{
			u8 scx;     // rSCX of the scanlines showing the title mon
			u8 ball_y;  // Y coordinate of the title ball, 0 if it doesn't move
		};

		// data/pokemon/title_mons.asm
		void load_title_mons();

		// LoadTitleMonSprite
		void load_title_mon_sprite();
		// DrawPlayerCharacter
		void draw_player_character();
		// PrintGameVersionOnTitleScreen
		void print_game_version_on_title_screen();
		// TitleScreenCopyTileMapToVRAM. dstOffsetInVram is into video memory, a tile map plus possibly an offset into it
		void title_screen_copy_tile_map_to_vram(u16 dstOffsetInVram);
		// TitleScreenPickNewMon: pick a random mon, different from the current one
		void pick_new_title_mon();
		bool is_starter(s32 titleMonIdx) const;

		// TitleScroll and TitleScreenAnimateBallIfStarterOut
		void add_title_scroll(FrameProgram& program, rsl::vector<TitleScrollFrame> frames);
		rsl::vector<TitleScrollFrame> title_scroll_frames(const u8* table, u8 startScx, bool animateBall) const;

		u8 random();

	private:
		GameContext& m_ctx;
		rex::InputMapping* m_input_mapping;

		// data/pokemon/title_mons.asm, only loaded while the title screen is active
		rsl::vector<rsl::string> m_title_mons;
		rsl::vector<rsl::string> m_starters;
		rsl::string m_front_pic_dir;

		s32 m_title_mon; // wTitleMonSpecies, index into m_title_mons
		u32 m_random_state;
	};
}

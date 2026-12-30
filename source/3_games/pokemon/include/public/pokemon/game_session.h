#pragma once

#include "rex_std/memory.h"
#include "rex_std/unordered_map.h"

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

#include "pokemon/system/frame_clock.h"
#include "pokemon/system/gfx_library.h"
#include "pokemon/system/joypad.h"
#include "pokemon/system/palette_commands.h"
#include "pokemon/system/screen_tile_map.h"
#include "pokemon/system/super_game_boy.h"

#include "rex_engine/gfx/rendering/lcd.h"

namespace pokemon
{
  struct StateInfo
  {
    GameState state;
    s32 num_frames_active;
  };

  class GameSession
  {
  public:
    GameSession();
    ~GameSession();

    // Function called after all systems have been initialized.
    // Useful to call if you need to do some setup as part of the first frame
    // that you don't want to repeat in the update loop
    void post_init();
    void update();

  private:
    void init_globals();
    void init_lcd();
    void init_state_tree();

    // Run a single Game Boy frame:
    // 1) Lcd::begin_frame drops the mid frame changes of rSCX made during the previous frame
    // 2) the game states write to the LCD and the screen's tile map
    // After that the renderer draws the LCD, see LcdPass.
    //
    // The original game can't write everything directly, because the LCD is drawing while the game code runs.
    // It writes the scroll, the window position and the sprites to RAM first (hSCX, hSCY, hWY and wShadowOAM),
    // and its VBlank handler copies them to the hardware once the LCD is done drawing (home/vblank.asm).
    // Here the LCD is only drawn after the game code of a frame is done, so the game can write to it directly
    void run_frame();
    void transition_to(GameState nextState);

  private:
    // The Game Boy systems, shared by all game states
    rex::gfx::Lcd m_lcd;
    ScreenTileMap m_screen_tile_map;
    Joypad m_joypad;
    GfxLibrary m_gfx;
    SuperGameBoy m_sgb;
    PaletteCommands m_palette_commands;
    GameContext m_ctx;

    // Runs the game at the Game Boy's frame rate, regardless of the display's refresh rate
    FrameClock m_clock;

    StateInfo m_state_info;
    // States are stored by pointer as they hand pointers to themselves to their StateTask
    rsl::unordered_map<GameState, rsl::unique_ptr<StateTask>> m_state_tree;
  };
}

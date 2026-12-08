#pragma once

#include "rex_std/memory.h"
#include "rex_std/unordered_map.h"

#include "pokemon/state_task.h"
#include "pokemon/game_context.h"

#include "pokemon/system/frame_clock.h"
#include "pokemon/system/gfx_library.h"
#include "pokemon/system/hardware.h"
#include "pokemon/system/joypad.h"
#include "pokemon/system/palette_commands.h"
#include "pokemon/system/super_game_boy.h"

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
    void init_hardware();
    void init_state_tree();

    // Run a single Game Boy frame
    void run_frame();
    void transition_to(GameState nextState);

  private:
    // The Game Boy systems, shared by all game states
    Hardware m_hw;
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

#pragma once

namespace pokemon
{
  enum class GameState
  {
    Copyright,      // Copyright screen
    BlackBorders,   // Black bars get drawn and the intro graphics get loaded
    GamefreakLogo,  // Shooting star, Game Freak logo flash and the falling stars
    Fight,          // Gengar vs Nidorino
    TitleScreen,    // Bouncing logo, version sliding in, Pokemon scrolling in and out
    StartMenu,      // Main menu: NEW GAME, OPTION (and CONTINUE once there are save files)
    OakIntro,       // Professor Oak's speech
    Overworld,
    Battle,
  };
}

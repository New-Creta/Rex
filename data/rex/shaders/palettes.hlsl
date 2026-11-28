// Colour palettes used to turn shades into colours.
// Layout must match ScreenPalettes in palettes.h
//
// Colours go through 2 steps before they end up on screen, the same way a Game Boy Color does it:
// 1) colour index (0-3, from the tile data) -> shade (0-3), using a palette register (rBGP, rOBP0, rOBP1)
// 2) shade -> colour, using one of the colour palettes below
// Games written for the original Game Boy use background palette 0 and sprite palettes 0 and 1.

#define NUM_COLORS_PER_PALETTE 4
#define NUM_COLOR_PALETTES 8

cbuffer Palettes : register(b1, RENDER_PASS_REGISTER_SPACE)
{
  float4 bg_palettes[NUM_COLOR_PALETTES * NUM_COLORS_PER_PALETTE];
  float4 obj_palettes[NUM_COLOR_PALETTES * NUM_COLORS_PER_PALETTE];
};

// Map a colour index onto a shade using a palette register (rBGP, rOBP0 or rOBP1)
uint apply_palette_register(uint paletteRegister, uint colorIdx)
{
  return (paletteRegister >> (colorIdx * 2)) & 3;
}

float4 bg_color(uint paletteIdx, uint shade)
{
  return bg_palettes[paletteIdx * NUM_COLORS_PER_PALETTE + shade];
}

float4 obj_color(uint paletteIdx, uint shade)
{
  return obj_palettes[paletteIdx * NUM_COLORS_PER_PALETTE + shade];
}

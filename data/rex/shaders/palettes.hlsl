// Colour palettes used to turn shades into colours.
// Layout must match ScreenPalettes in palettes.h
//
// Colours go through 2 steps before they end up on screen, the same way a Game Boy Color does it:
// 1) colour index (0-3, from the tile data) -> shade (0-3), using a palette register (rBGP, rOBP0, rOBP1)
//    see apply_palette_register
// 2) shade -> colour, using one of the colour palettes below
//    see bg_color and obj_color
//
// A Game Boy Color has 8 background and 8 sprite colour palettes, a tile picks which one it uses.
// The original Game Boy has no colour palettes at all, only the palette registers.
// It has 1 register for the background (rBGP) and 2 for sprites (rOBP0 and rOBP1), each sprite picks one of the 2 using bit 4 of its OAM attributes.
// To give games written for the original Game Boy colours, every register is tied to a colour palette:
//   rBGP  -> background palette 0, the callers always pass paletteIdx 0 to bg_color
//   rOBP0 -> sprite palette 0,     the callers pass paletteIdx 0 to obj_color for sprites using rOBP0
//   rOBP1 -> sprite palette 1,     the callers pass paletteIdx 1 to obj_color for sprites using rOBP1
// The other palettes are never read by these games, they only exist so Game Boy Color games could use them.
// See lcd.hlsl for a caller that picks the palette index based on the sprite's OAM attributes.
//
// On a Super Game Boy, the picture gets coloured after the LCD produced it. There's a palette for every 8x8 pixel area of the screen (20x18 in total),
// picking 1 of 4 colour palettes, these are background palettes 0-3. This is the "region palette" of a pixel.
//   background -> background palette of the pixel's 8x8 pixel area, the callers pass the region palette to bg_color
//   sprites    -> background palette of the pixel's 8x8 pixel area as well, the Super Game Boy can't tell sprites and the background apart.
//                 rOBP0 and rOBP1 still pick the shade, but no longer the colour palette
// The 4 palettes share colour 0, the game uploads the same colour 0 into all of them.
// See region_palette in lcd.hlsl.
//
// =========================================
// MEMORY LAYOUT
// =========================================
// Every colour is a float4 (linear rgba, 0-1), which is exactly 1 cbuffer register (16 bytes), so there is no padding.
// The palettes are stored back to back, every palette holding 1 colour per shade, from shade 0 to shade 3.
// The colour of a shade in a palette lives at index: paletteIdx * NUM_COLORS_PER_PALETTE + shade
//
// byte offset | array index         | contents
// ------------+---------------------+---------------------------------------
//    0 -   63 | bg_palettes[0-3]    | background palette 0, shade 0-3  <-- used by rBGP
//   64 -  127 | bg_palettes[4-7]    | background palette 1, shade 0-3
//     ...     |       ...           | ...
//  448 -  511 | bg_palettes[28-31]  | background palette 7, shade 0-3
//  512 -  575 | obj_palettes[0-3]   | sprite palette 0, shade 0-3      <-- used by rOBP0
//  576 -  639 | obj_palettes[4-7]   | sprite palette 1, shade 0-3      <-- used by rOBP1
//     ...     |       ...           | ...
//  960 - 1023 | obj_palettes[28-31] | sprite palette 7, shade 0-3
//
// 1024 bytes in total

#define NUM_COLORS_PER_PALETTE 4
#define NUM_COLOR_PALETTES 8

cbuffer Palettes : register(b1, RENDER_PASS_REGISTER_SPACE)
{
  float4 bg_palettes[NUM_COLOR_PALETTES * NUM_COLORS_PER_PALETTE];
  float4 obj_palettes[NUM_COLOR_PALETTES * NUM_COLORS_PER_PALETTE];
};

// Step 1: map a colour index onto a shade using a palette register (rBGP, rOBP0 or rOBP1)
//
// A palette register is 1 byte, holding 4 shades of 2 bits each. The colour index picks which of the 4 to use:
//   bit 7-6: shade for colour index 3
//   bit 5-4: shade for colour index 2
//   bit 3-2: shade for colour index 1
//   bit 1-0: shade for colour index 0
// Shifting by colorIdx * 2 moves the 2 bits of that colour index down to bit 0-1, the & 3 masks off the rest.
//
// eg. rBGP == 0xE4 == 0b11'10'01'00 maps every colour index onto the shade with the same number (the default)
//     colorIdx 2 -> (0xE4 >> 4) & 3 == 0b1110 & 0b11 == 2
// eg. rBGP == 0x1B == 0b00'01'10'11 inverts the colours
//     colorIdx 0 -> (0x1B >> 0) & 3 == 3
//
// Games fade the screen in and out by changing these registers, which is why this step can't be skipped.
uint apply_palette_register(uint paletteRegister, uint colorIdx)
{
  return (paletteRegister >> (colorIdx * 2)) & 3;
}

// Step 2: return the colour of a shade in one of the background colour palettes
// paletteIdx: which of the 8 background palettes to use (0-7), games written for the original Game Boy always use 0
//             On a Super Game Boy this is the region palette of the pixel (0-3)
// shade: the output of apply_palette_register (0-3)
float4 bg_color(uint paletteIdx, uint shade)
{
  return bg_palettes[paletteIdx * NUM_COLORS_PER_PALETTE + shade];
}

// Step 2: return the colour of a shade in one of the sprite colour palettes
// paletteIdx: which of the 8 sprite palettes to use (0-7), games written for the original Game Boy
//             use 0 for sprites that use rOBP0 and 1 for sprites that use rOBP1
// shade: the output of apply_palette_register (0-3)
float4 obj_color(uint paletteIdx, uint shade)
{
  return obj_palettes[paletteIdx * NUM_COLORS_PER_PALETTE + shade];
}

#include "defines.hlsl"
#include "palettes.hlsl"

// Draws a frame the same way the Game Boy's LCD does.
// Every pixel on the render target figures out which Game Boy pixel it represents
// and then calculates that pixel's colour from video memory, OAM and the LCD registers.
// There are no textures, everything is decoded from the Game Boy's native formats.
// When the frame comes from a Super Game Boy, the colour palette of every pixel is picked by the 8x8 pixel area of the screen it's in.
//
// A frame is drawn with 1 draw per range of scanlines that share the same registers.
// A scissor rect limits each draw to its scanlines, the registers of the range are bound right before it's drawn.

// $8000-$9FFF, laid out like Vram in lcd_frame.h
//    0 - 6143: 3 blocks of 128 tiles, 16 bytes per tile
// 6144 - 8191: 2 tile maps of 32x32 tile ids, 1 byte per tile id
ByteAddressBuffer Vram : register(t0, RENDER_PASS_REGISTER_SPACE);

// $FE00-$FE9F, 40 entries of 4 bytes: Y, X, tile, attributes. Laid out like Oam in lcd_frame.h
ByteAddressBuffer Oam : register(t1, RENDER_PASS_REGISTER_SPACE);

// A Super Game Boy palette (0-3) for every 8x8 pixel area of the screen, 1 byte per area, row by row
ByteAddressBuffer SgbAttributes : register(t2, RENDER_PASS_REGISTER_SPACE);

// The same for the entire frame
// Layout must match LcdMetaData in lcd_pass.cpp
cbuffer LcdMetaData : register(b0, RENDER_PASS_REGISTER_SPACE)
{
  float2 inv_render_target_size;
  uint sgb_enabled; // non zero when the frame is coloured by a Super Game Boy
};

// b1 is used by the Palettes in palettes.hlsl

// The registers of the range of scanlines being drawn
// Layout must match LcdRegistersGpu in lcd_pass.cpp
cbuffer LcdRegisters : register(b2, RENDER_PASS_REGISTER_SPACE)
{
  uint rLCDC;
  uint rSCY;
  uint rSCX;
  uint rWY;
  uint rWX;
  uint rBGP;
  uint rOBP0;
  uint rOBP1;
};

static const uint SCREEN_WIDTH_PX = 160;
static const uint SCREEN_HEIGHT_PX = 144;

static const uint NUM_BYTES_PER_TILE = 16;
static const uint TILE_MAPS_OFFSET = 384 * NUM_BYTES_PER_TILE; // $9800
static const uint TILE_MAP_WIDTH = 32;
static const uint TILE_MAP_SIZE = TILE_MAP_WIDTH * TILE_MAP_WIDTH;

static const uint SGB_ATTRIBUTE_MAP_WIDTH = 20;
static const uint SGB_AREA_SIZE_PX = 8;

static const uint NUM_OAM_ENTRIES = 40;
static const uint NUM_BYTES_PER_OAM_ENTRY = 4;
static const uint MAX_SPRITES_PER_LINE = 10;
static const uint OAM_Y_OFFSET = 16;
static const uint OAM_X_OFFSET = 8;

// rLCDC bits
static const uint LCDC_BG_ENABLE = 1 << 0;
static const uint LCDC_OBJ_ENABLE = 1 << 1;
static const uint LCDC_OBJ_8X16 = 1 << 2;
static const uint LCDC_BG_MAP_9C00 = 1 << 3;
static const uint LCDC_TILE_DATA_8000 = 1 << 4;
static const uint LCDC_WINDOW_ENABLE = 1 << 5;
static const uint LCDC_WINDOW_MAP_9C00 = 1 << 6;
static const uint LCDC_ENABLE = 1 << 7;

// OAM attribute bits
static const uint OAM_OBP1 = 1 << 4;
static const uint OAM_HFLIP = 1 << 5;
static const uint OAM_VFLIP = 1 << 6;
static const uint OAM_BEHIND_BG = 1 << 7;

// =========================================
// VERTEX SHADER
// =========================================

struct VertexIn
{
  float2 LocalPos : POSITION; // Full screen quad, in NDC
  float2 Uv : TEXCOORD0;
};

struct VertexOut
{
  float4 PosH : SV_POSITION;
};

VertexOut VSMain(VertexIn vin)
{
  VertexOut vout;
  vout.PosH = float4(vin.LocalPos, 0.0f, 1.0f);
  return vout;
}

// =========================================
// PIXEL SHADER
// =========================================

// Loads always need to be 4 byte aligned, so load the word holding the byte and shift it out
uint load_byte(ByteAddressBuffer buffer, uint offset)
{
  uint word = buffer.Load(offset & ~3);
  return (word >> ((offset & 3) * 8)) & 0xFF;
}

// Decode the colour index (0-3) of a single pixel of a tile stored in 2bpp format
// Every row of a tile is 2 bytes: the low bits of the row's pixels, followed by the high bits
// The most significant bit holds the leftmost pixel
uint load_color_index(uint vramTileIdx, uint x, uint y)
{
  // Every row starts at an even offset, so both bytes of the row are in the same 4 byte word
  uint row_offset = vramTileIdx * NUM_BYTES_PER_TILE + y * 2;
  uint row = Vram.Load(row_offset & ~3) >> ((row_offset & 3) * 8);

  uint bit = 7 - x;
  uint low_bit = (row >> bit) & 1;
  uint high_bit = (row >> (8 + bit)) & 1;
  return (high_bit << 1) | low_bit;
}

// Convert a tile id from a tile map into an index into video memory
// With LCDC bit 4 set, tile ids 0-255 map onto $8000-$8FFF (vChars0 and vChars1)
// Otherwise tile ids 0-127 map onto $9000-$97FF (vChars2) and 128-255 onto $8800-$8FFF (vChars1)
uint bg_tile_id_to_vram_idx(uint tileId)
{
  bool unsigned_addressing = (rLCDC & LCDC_TILE_DATA_8000) != 0;
  return (unsigned_addressing || tileId >= 128) ? tileId : 256 + tileId;
}

// Return the colour index of the background or window at a pixel coordinate within a tile map
uint tile_map_color_index(uint mapIdx, uint2 mapCoord)
{
  uint tile_id = load_byte(Vram, TILE_MAPS_OFFSET + mapIdx * TILE_MAP_SIZE + (mapCoord.y / 8) * TILE_MAP_WIDTH + (mapCoord.x / 8));
  return load_color_index(bg_tile_id_to_vram_idx(tile_id), mapCoord.x % 8, mapCoord.y % 8);
}

// The Super Game Boy palette (0-3) of the 8x8 pixel area of the screen a pixel is in.
// The attribute map is fixed to the screen, so the pixel is used as is, without applying any scrolling
uint region_palette(uint2 pixel)
{
  uint2 area = pixel / SGB_AREA_SIZE_PX;
  return load_byte(SgbAttributes, area.y * SGB_ATTRIBUTE_MAP_WIDTH + area.x);
}

float4 PSMain(VertexOut pin) : SV_Target
{
  // Figure out which pixel of the Game Boy screen we're drawing
  uint2 pixel = uint2(pin.PosH.xy * inv_render_target_size * float2(SCREEN_WIDTH_PX, SCREEN_HEIGHT_PX));
  pixel = min(pixel, uint2(SCREEN_WIDTH_PX - 1, SCREEN_HEIGHT_PX - 1));

  // On a Super Game Boy, the 8x8 pixel area the pixel is in picks the background palette.
  // Otherwise the background always uses palette 0, the only one an original Game Boy has
  uint bg_palette_idx = sgb_enabled ? region_palette(pixel) : 0;

  // While the LCD is off, nothing gets drawn
  if (!(rLCDC & LCDC_ENABLE))
  {
    return bg_color(bg_palette_idx, 0);
  }

  // -----------------------------------------
  // Background and window
  // -----------------------------------------
  uint bg_color_idx = 0;
  float4 color = bg_color(bg_palette_idx, 0);
  if (rLCDC & LCDC_BG_ENABLE)
  {
    bool in_window = (rLCDC & LCDC_WINDOW_ENABLE) && pixel.y >= rWY && pixel.x + 7 >= rWX;
    if (in_window)
    {
      uint map_idx = (rLCDC & LCDC_WINDOW_MAP_9C00) ? 1 : 0;
      uint2 map_coord = uint2(pixel.x + 7 - rWX, pixel.y - rWY);
      bg_color_idx = tile_map_color_index(map_idx, map_coord);
    }
    else
    {
      // The tile map is 256x256 pixels and wraps around
      uint map_idx = (rLCDC & LCDC_BG_MAP_9C00) ? 1 : 0;
      uint2 map_coord = uint2((pixel.x + rSCX) & 0xFF, (pixel.y + rSCY) & 0xFF);
      bg_color_idx = tile_map_color_index(map_idx, map_coord);
    }

    color = bg_color(bg_palette_idx, apply_palette_register(rBGP, bg_color_idx));
  }

  // -----------------------------------------
  // Sprites
  // -----------------------------------------
  if (rLCDC & LCDC_OBJ_ENABLE)
  {
    uint sprite_height = (rLCDC & LCDC_OBJ_8X16) ? 16 : 8;

    // The LCD only draws the first 10 sprites (in OAM order) on a scanline
    // Of those, the sprite with the lowest X coordinate wins, if equal, the one first in OAM wins
    uint num_sprites_on_line = 0;
    uint best_x = 0xFFFFFFFF;
    uint best_color_idx = 0;
    uint best_attributes = 0;

    [loop]
    for (uint i = 0; i < NUM_OAM_ENTRIES && num_sprites_on_line < MAX_SPRITES_PER_LINE; ++i)
    {
      uint entry = Oam.Load(i * NUM_BYTES_PER_OAM_ENTRY);
      uint oam_y = entry & 0xFF;
      uint oam_x = (entry >> 8) & 0xFF;
      uint tile = (entry >> 16) & 0xFF;
      uint attributes = (entry >> 24) & 0xFF;

      // Is this sprite on this scanline?
      int row = int(pixel.y + OAM_Y_OFFSET) - int(oam_y);
      if (row < 0 || row >= int(sprite_height))
      {
        continue;
      }
      ++num_sprites_on_line;

      // Is this sprite on this pixel?
      int col = int(pixel.x + OAM_X_OFFSET) - int(oam_x);
      if (col < 0 || col >= 8 || oam_x >= best_x)
      {
        continue;
      }

      uint x = (attributes & OAM_HFLIP) ? 7 - col : col;
      uint y = (attributes & OAM_VFLIP) ? sprite_height - 1 - row : row;
      if (sprite_height == 16)
      {
        tile = (tile & 0xFE) + (y / 8);
        y %= 8;
      }

      // Colour index 0 is transparent for sprites
      // Sprites always use $8000-$8FFF, so the tile is the index into video memory
      uint color_idx = load_color_index(tile, x, y);
      if (color_idx == 0)
      {
        continue;
      }

      best_x = oam_x;
      best_color_idx = color_idx;
      best_attributes = attributes;
    }

    // A sprite behind the background only shows on top of background colour index 0
    bool sprite_visible = best_color_idx != 0 && !((best_attributes & OAM_BEHIND_BG) && bg_color_idx != 0);
    if (sprite_visible)
    {
      bool use_obp1 = (best_attributes & OAM_OBP1) != 0;
      uint palette_register = use_obp1 ? rOBP1 : rOBP0;
      uint shade = apply_palette_register(palette_register, best_color_idx);

      // The Super Game Boy only sees the shades the LCD outputs, it can't tell sprites and the background apart.
      // So a sprite gets the background palette of the 8x8 pixel area it's in, rOBP0 and rOBP1 only pick the shade.
      // Without a Super Game Boy, sprites using rOBP0 use sprite palette 0 and sprites using rOBP1 use sprite palette 1
      color = sgb_enabled
        ? bg_color(bg_palette_idx, shade)
        : obj_color(use_obp1 ? 1 : 0, shade);
    }
  }

  return float4(color.rgb, 1.0f);
}

#include "defines.hlsl"
#include "palettes.hlsl"

// Draws a frame the same way the Game Boy's LCD does.
// Every pixel on the render target figures out which Game Boy pixel it represents
// and then calculates that pixel's colour from video memory, OAM and the LCD registers.
// There are no textures, everything is decoded from the Game Boy's native formats.
// When the frame comes from a Super Game Boy, the colour palette of every pixel is picked by the 8x8 cell of the screen it's in.

// All video memory, laid out like LcdFrame in lcd_frame.h
ByteAddressBuffer Lcd : register(t0, RENDER_PASS_REGISTER_SPACE);

cbuffer LcdMetaData : register(b0, RENDER_PASS_REGISTER_SPACE)
{
  float2 inv_render_target_size;
};

static const uint SCREEN_WIDTH_PX = 160;
static const uint SCREEN_HEIGHT_PX = 144;

static const uint TILE_DATA_OFFSET = 0;                                       // $8000-$97FF, 384 tiles of 16 bytes
static const uint BG_MAPS_OFFSET = TILE_DATA_OFFSET + 384 * 16;               // $9800-$9FFF, 2 maps of 32x32 tiles
static const uint OAM_OFFSET = BG_MAPS_OFFSET + 2 * 32 * 32;                  // 40 sprites of 4 bytes
static const uint LINE_REGISTERS_OFFSET = OAM_OFFSET + 40 * 4;                // 8 bytes per scanline
static const uint SGB_ATTRIBUTES_OFFSET = LINE_REGISTERS_OFFSET + 144 * 8;     // 20x18 cells of 1 byte
static const uint SGB_ENABLED_OFFSET = SGB_ATTRIBUTES_OFFSET + 20 * 18;        // 4 bytes, non zero on a Super Game Boy

static const uint SGB_ATTRIBUTE_MAP_WIDTH = 20;
static const uint SGB_CELL_SIZE_PX = 8;

static const uint NUM_OAM_ENTRIES = 40;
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

struct LineRegisters
{
  uint lcdc;
  uint scy;
  uint scx;
  uint wy;
  uint wx;
  uint bgp;
  uint obp0;
  uint obp1;
};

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

uint load_byte(uint offset)
{
  // Loads always need to be 4 byte aligned, so load the word holding the byte and shift it out
  uint word = Lcd.Load(offset & ~3);
  return (word >> ((offset & 3) * 8)) & 0xFF;
}

LineRegisters load_line_registers(uint scanline)
{
  uint2 words = Lcd.Load2(LINE_REGISTERS_OFFSET + scanline * 8);

  LineRegisters regs;
  regs.lcdc = words.x & 0xFF;
  regs.scy = (words.x >> 8) & 0xFF;
  regs.scx = (words.x >> 16) & 0xFF;
  regs.wy = (words.x >> 24) & 0xFF;
  regs.wx = words.y & 0xFF;
  regs.bgp = (words.y >> 8) & 0xFF;
  regs.obp0 = (words.y >> 16) & 0xFF;
  regs.obp1 = (words.y >> 24) & 0xFF;
  return regs;
}

// Decode the colour index (0-3) of a single pixel of a tile stored in 2bpp format
// Every row of a tile is 2 bytes: the low bits of the row's pixels, followed by the high bits
// The most significant bit holds the leftmost pixel
uint load_color_index(uint vramTileIdx, uint x, uint y)
{
  // Every row starts at an even offset, so both bytes of the row are in the same 4 byte word
  uint row_offset = TILE_DATA_OFFSET + vramTileIdx * 16 + y * 2;
  uint row = Lcd.Load(row_offset & ~3) >> ((row_offset & 3) * 8);

  uint bit = 7 - x;
  uint low_bit = (row >> bit) & 1;
  uint high_bit = (row >> (8 + bit)) & 1;
  return (high_bit << 1) | low_bit;
}

// Convert a tile id from a background map into an index into video memory
// With LCDC bit 4 set, tile ids 0-255 map onto $8000-$8FFF
// Otherwise tile ids 0-127 map onto $9000-$97FF and 128-255 onto $8800-$8FFF
uint bg_tile_id_to_vram_idx(uint tileId, uint lcdc)
{
  bool unsigned_addressing = (lcdc & LCDC_TILE_DATA_8000) != 0;
  return (unsigned_addressing || tileId >= 128) ? tileId : 256 + tileId;
}

// Return the colour index of the background or window at a coordinate within a background map
uint bg_map_color_index(uint mapIdx, uint2 mapCoord, uint lcdc)
{
  uint tile_id = load_byte(BG_MAPS_OFFSET + mapIdx * 32 * 32 + (mapCoord.y / 8) * 32 + (mapCoord.x / 8));
  return load_color_index(bg_tile_id_to_vram_idx(tile_id, lcdc), mapCoord.x % 8, mapCoord.y % 8);
}

// The Super Game Boy palette (0-3) of the 8x8 cell a pixel of the screen is in.
// The attribute map is fixed to the screen, so the pixel is used as is, without applying any scrolling
uint region_palette(uint2 pixel)
{
  uint2 cell = pixel / SGB_CELL_SIZE_PX;
  return load_byte(SGB_ATTRIBUTES_OFFSET + cell.y * SGB_ATTRIBUTE_MAP_WIDTH + cell.x);
}

float4 PSMain(VertexOut pin) : SV_Target
{
  // Figure out which pixel of the Game Boy screen we're drawing
  uint2 pixel = uint2(pin.PosH.xy * inv_render_target_size * float2(SCREEN_WIDTH_PX, SCREEN_HEIGHT_PX));
  pixel = min(pixel, uint2(SCREEN_WIDTH_PX - 1, SCREEN_HEIGHT_PX - 1));

  LineRegisters regs = load_line_registers(pixel.y);

  // On a Super Game Boy, the cell the pixel is in picks the background palette.
  // Otherwise the background always uses palette 0, the only one an original Game Boy has
  bool sgb_enabled = Lcd.Load(SGB_ENABLED_OFFSET) != 0;
  uint bg_palette_idx = sgb_enabled ? region_palette(pixel) : 0;

  // While the LCD is off, nothing gets drawn
  if (!(regs.lcdc & LCDC_ENABLE))
  {
    return bg_color(bg_palette_idx, 0);
  }

  // -----------------------------------------
  // Background and window
  // -----------------------------------------
  uint bg_color_idx = 0;
  float4 color = bg_color(bg_palette_idx, 0);
  if (regs.lcdc & LCDC_BG_ENABLE)
  {
    bool in_window = (regs.lcdc & LCDC_WINDOW_ENABLE) && pixel.y >= regs.wy && pixel.x + 7 >= regs.wx;
    if (in_window)
    {
      uint map_idx = (regs.lcdc & LCDC_WINDOW_MAP_9C00) ? 1 : 0;
      uint2 map_coord = uint2(pixel.x + 7 - regs.wx, pixel.y - regs.wy);
      bg_color_idx = bg_map_color_index(map_idx, map_coord, regs.lcdc);
    }
    else
    {
      uint map_idx = (regs.lcdc & LCDC_BG_MAP_9C00) ? 1 : 0;
      uint2 map_coord = uint2((pixel.x + regs.scx) & 0xFF, (pixel.y + regs.scy) & 0xFF);
      bg_color_idx = bg_map_color_index(map_idx, map_coord, regs.lcdc);
    }

    color = bg_color(bg_palette_idx, apply_palette_register(regs.bgp, bg_color_idx));
  }

  // -----------------------------------------
  // Sprites
  // -----------------------------------------
  if (regs.lcdc & LCDC_OBJ_ENABLE)
  {
    uint sprite_height = (regs.lcdc & LCDC_OBJ_8X16) ? 16 : 8;

    // The LCD only draws the first 10 sprites (in OAM order) on a scanline
    // Of those, the sprite with the lowest X coordinate wins, if equal, the one first in OAM wins
    uint num_sprites_on_line = 0;
    uint best_x = 0xFFFFFFFF;
    uint best_color_idx = 0;
    uint best_attributes = 0;

    [loop]
    for (uint i = 0; i < NUM_OAM_ENTRIES && num_sprites_on_line < MAX_SPRITES_PER_LINE; ++i)
    {
      uint entry = Lcd.Load(OAM_OFFSET + i * 4);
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
      uint palette_register = use_obp1 ? regs.obp1 : regs.obp0;
      uint shade = apply_palette_register(palette_register, best_color_idx);

      // The Super Game Boy only sees the shades the LCD outputs, it can't tell sprites and the background apart.
      // So a sprite gets the background palette of the cell it's in, rOBP0 and rOBP1 only pick the shade.
      // Without a Super Game Boy, sprites using rOBP0 use sprite palette 0 and sprites using rOBP1 use sprite palette 1
      color = sgb_enabled
        ? bg_color(bg_palette_idx, shade)
        : obj_color(use_obp1 ? 1 : 0, shade);
    }
  }

  return float4(color.rgb, 1.0f);
}

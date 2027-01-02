#include "defines.hlsl"
#include "palettes.hlsl"
#include "tiles.hlsl"

// Draws a frame the same way the Game Boy's LCD does.
// Every pixel on the render target figures out which Game Boy pixel it represents
// and then calculates that pixel's colour from video memory, OAM and the LCD registers.
// There are no textures, everything is decoded from the Game Boy's native formats.
// When the frame comes from a Super Game Boy, the colour palette of every pixel is picked by the 8x8 pixel area of the screen it's in.
//
// A frame is drawn with 1 draw per range of scanlines that share the same registers.
// A scissor rect limits each draw to its scanlines, the registers of the range are bound right before it's drawn.
//
// The terms used for the colour of a pixel, in the order they're calculated. See palettes.hlsl for the details:
//
// term         | value       | what it is                           | where it comes from
// -------------+-------------+--------------------------------------+---------------------------------------------------------
// colour index | 0-3         | the pixel's value in its tile        | the tile data, see load_color_index
// shade        | 0-3         | how dark the pixel is                | the colour index, mapped by a palette register
//              |             | 0 = lightest, 3 = darkest            | (rBGP, rOBP0 or rOBP1), see apply_palette_register
// colour       | linear rgba | the colour that ends up on screen    | the shade, looked up in a colour palette
//              |             |                                      | (bg_palettes or obj_palettes), see bg_color and obj_color
//
// Which colour palette the shade is looked up in:
//
//                      | original Game Boy | Super Game Boy
// ---------------------+-------------------+---------------------------------------------------------
// background, window   | bg palette 0      | bg palette of the 8x8 pixel area of the screen (0-3)
// sprite using rOBP0   | obj palette 0     | same as the background
// sprite using rOBP1   | obj palette 1     | same as the background

// Video memory is split into 2 views, one for each kind of data it holds. See Vram in lcd.h

// $8000-$97FF, 3 blocks of 128 tiles, 16 bytes per tile
ByteAddressBuffer TileData : register(t0, RENDER_PASS_REGISTER_SPACE);

// $9800-$9FFF, 2 tile maps of 32x32 tile ids, 1 byte per tile id
static const uint TILE_MAP_WIDTH = 32;
static const uint TILE_MAP_SIZE = TILE_MAP_WIDTH * TILE_MAP_WIDTH;
ByteAddressBuffer TileIds : register(t1, RENDER_PASS_REGISTER_SPACE);

// $FE00-$FE9F, 40 entries of 4 bytes: Y, X, tile, attributes. Laid out like Oam in lcd.h
static const uint NUM_OAM_ENTRIES = 40;
static const uint NUM_BYTES_PER_OAM_ENTRY = 4;
ByteAddressBuffer Oam : register(t2, RENDER_PASS_REGISTER_SPACE);

// A Super Game Boy palette (0-3) for every 8x8 pixel area of the screen, 1 byte per area, row by row
ByteAddressBuffer SgbAttributes : register(t3, RENDER_PASS_REGISTER_SPACE);

// The same for the entire frame
// Layout must match LcdMetaData in lcd_pass.cpp
static const uint SGB_ATTRIBUTE_MAP_WIDTH = 20;
static const uint SGB_AREA_SIZE_PX = 8;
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

// rLCDC bits
static const uint LCDC_BG_ENABLE = 1 << 0;
static const uint LCDC_OBJ_ENABLE = 1 << 1;
static const uint LCDC_OBJ_8X16 = 1 << 2;
static const uint LCDC_BG_MAP_9C00 = 1 << 3;
static const uint LCDC_TILE_DATA_8000 = 1 << 4;
static const uint LCDC_WINDOW_ENABLE = 1 << 5;
static const uint LCDC_WINDOW_MAP_9C00 = 1 << 6;
// Bit 7 turns the LCD on. It's not checked here, LcdPass doesn't draw anything while the LCD is off

// OAM attribute bits
static const uint OAM_OBP1 = 1 << 4;
static const uint OAM_HFLIP = 1 << 5;
static const uint OAM_VFLIP = 1 << 6;
static const uint OAM_BEHIND_BG = 1 << 7;

static const uint SCREEN_WIDTH_PX = 160;
static const uint SCREEN_HEIGHT_PX = 144;

static const uint MAX_SPRITES_PER_LINE = 10;
static const uint OAM_Y_OFFSET = 16;
static const uint OAM_X_OFFSET = 8;

// rWX holds the window's X position on the screen plus 7, so the window starts at the left edge of the screen when rWX is 7
static const uint WINDOW_X_OFFSET = 7;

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

// Convert a tile id from a tile map into the index of its tile in the tile data
// With LCDC bit 4 set, tile ids 0-255 map onto $8000-$8FFF (vChars0 and vChars1)
// Otherwise tile ids 0-127 map onto $9000-$97FF (vChars2) and 128-255 onto $8800-$8FFF (vChars1)
uint bg_tile_id_to_tile_idx(uint tileId)
{
  bool unsigned_addressing = (rLCDC & LCDC_TILE_DATA_8000) != 0;
  return (unsigned_addressing || tileId >= 128) ? tileId : 256 + tileId;
}

// Return the colour index of the background or window at a pixel coordinate within a tile map
uint tile_map_color_index(uint mapIdx, uint2 mapCoord)
{
  // Find the tile the pixel is in. A tile is 8x8 pixels, so dividing by the tile size gives its column and row in the tile map
  // eg. pixel { 21, 10 } -> column 2, row 1
  uint2 tile_coord = mapCoord / TILE_SIZE_PX;

  // Find where the id of that tile is stored. Every tile id is 1 byte, so counting tile ids is counting bytes:
  //   mapIdx * TILE_MAP_SIZE        skip the first tile map if we need the second one
  //   tile_coord.y * TILE_MAP_WIDTH skip the rows above the tile, the tile ids are stored row by row
  //   tile_coord.x                  skip the tiles to the left of it in its own row
  // eg. column 2, row 1 of the second tile map -> 1 * 1024 + 1 * 32 + 2 == 1058
  uint tile_id_offset = mapIdx * TILE_MAP_SIZE + tile_coord.y * TILE_MAP_WIDTH + tile_coord.x;
  uint tile_id = load_byte(TileIds, tile_id_offset);

  // The division above dropped the remainder, which is how far the pixel is into its tile (0-7).
  // That's the pixel of the tile we need to draw
  // eg. pixel { 21, 10 } -> pixel { 5, 2 } of the tile
  uint2 pixel_in_tile = mapCoord % TILE_SIZE_PX;
  return load_color_index(TileData, bg_tile_id_to_tile_idx(tile_id), pixel_in_tile);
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

  // -----------------------------------------
  // Background and window
  // -----------------------------------------
  uint bg_color_idx = 0;
  float4 color = bg_color(bg_palette_idx, 0);
  if (rLCDC & LCDC_BG_ENABLE)
  {
    bool in_window = (rLCDC & LCDC_WINDOW_ENABLE) && pixel.y >= rWY && pixel.x + WINDOW_X_OFFSET >= rWX;
    if (in_window)
    {
      uint map_idx = (rLCDC & LCDC_WINDOW_MAP_9C00) ? 1 : 0;
      uint2 map_coord = uint2(pixel.x + WINDOW_X_OFFSET - rWX, pixel.y - rWY);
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
    // Sprites are 1 tile wide and either 1 or 2 tiles tall
    bool tall_sprites = (rLCDC & LCDC_OBJ_8X16) != 0;
    uint sprite_height = tall_sprites ? 2 * TILE_SIZE_PX : TILE_SIZE_PX;

    // The LCD only draws the first 10 sprites (in OAM order) on a scanline
    // Of those, the sprite with the lowest X coordinate wins, if equal, the one first in OAM wins
    uint num_sprites_on_line = 0;
    uint best_x = 0xFFFFFFFF;
    uint best_color_idx = 0;
    uint best_attributes = 0;

    [loop]
    for (uint i = 0; i < NUM_OAM_ENTRIES && num_sprites_on_line < MAX_SPRITES_PER_LINE; ++i)
    {
      // An entry is exactly 4 bytes, so a single load gets all of it. The first byte (Y) ends up in the lowest bits
      uint entry = Oam.Load(i * NUM_BYTES_PER_OAM_ENTRY);
      uint oam_y = entry & 0xFF;
      uint oam_x = (entry >> 8) & 0xFF;
      uint tile = (entry >> 16) & 0xFF;
      uint attributes = (entry >> 24) & 0xFF;

      // Is this sprite on this scanline?
      // OAM holds the sprite's screen Y + 16, so a sprite can be partially above the screen without needing negative numbers.
      // Adding the same 16 to the pixel lets us compare the 2. The difference is the row of the sprite this scanline goes through,
      // counting from the top of the sprite. Negative means the sprite starts below this scanline,
      // sprite_height or more means it ended above it
      // eg. oam_y 20 is a sprite at screen Y 4. For the pixel at Y 6 that's (6 + 16) - 20 == row 2 of the sprite
      int row = int(pixel.y + OAM_Y_OFFSET) - int(oam_y);
      if (row < 0 || row >= int(sprite_height))
      {
        continue;
      }

      // Every sprite on the scanline counts towards the limit of 10, also when it doesn't cover this pixel
      ++num_sprites_on_line;

      // Is this sprite on this pixel?
      // The same as for the row, but OAM holds the sprite's screen X + 8 and a sprite is always 1 tile wide.
      // Also skip the sprite if we already found one with a lower or equal X coordinate, as that one is drawn on top
      int col = int(pixel.x + OAM_X_OFFSET) - int(oam_x);
      if (col < 0 || col >= int(TILE_SIZE_PX) || oam_x >= best_x)
      {
        continue;
      }

      // Convert the column and row on the screen into the pixel of the sprite that's drawn there.
      // A flipped sprite is mirrored, so it's read from the opposite side: the first column shows the last pixel
      uint x = (attributes & OAM_HFLIP) ? TILE_SIZE_PX - 1 - uint(col) : uint(col);
      uint y = (attributes & OAM_VFLIP) ? sprite_height - 1 - uint(row) : uint(row);

      // A tall sprite is 2 tiles on top of each other, but OAM only holds 1 tile id.
      // The 2 tiles are always next to each other in video memory: an even tile id for the top half, the odd one after it for the bottom half.
      // So far y is a row of the whole sprite (0-15), turn it into the tile that row is in and the row within that tile (0-7)
      if (tall_sprites)
      {
        // The LCD ignores the lowest bit of the tile id. Clearing it always gives the top tile, whichever of the 2 the game put in OAM
        // eg. tile id 6 and 7 both give top tile 6
        uint top_tile = tile & ~1;

        // 0 for the rows in the top tile (0-7), 1 for the rows in the bottom tile (8-15).
        // y is already flipped at this point, so flipping a tall sprite vertically swaps its 2 tiles as well
        uint tile_in_sprite = y / TILE_SIZE_PX;
        tile = top_tile + tile_in_sprite;

        // The row within that tile
        // eg. y 11 -> bottom tile, row 3
        y %= TILE_SIZE_PX;
      }

      // Colour index 0 is transparent for sprites
      // Sprites always use $8000-$8FFF, so the tile id is the index into the tile data
      uint color_idx = load_color_index(TileData, tile, uint2(x, y));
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

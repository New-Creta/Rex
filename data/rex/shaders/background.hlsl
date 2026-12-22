#include "defines.hlsl"
#include "palettes.hlsl"

// Renders the background layer, the same way the Game Boy did it.
// The Game Boy never had textures. Instead it had a block of VRAM holding tiles in 2 bits per pixel (2bpp) format
// and a background map, holding a tile index for every tile on screen.
// This shader mimics that, there is no texture and no sampler. Tile data is decoded manually.

// This buffer holds the index of each tile on screen, starting from the top left.
// Using this information, we know which tile to fetch from the tile data
// Each index is only 1 byte, so you need to use bit shifting to unpack it
// TLDR: this maps instance id --> tile id in the tile data
ByteAddressBuffer ScreenTileIndices : register(t0, RENDER_PASS_REGISTER_SPACE);

// This buffer holds the pixels of every tile in the tileset, in the Game Boy's native 2bpp format
// Every 8x8 tile takes 16 bytes, 2 bytes per row of pixels:
// byte 0: the low bit of the colour index of each pixel in the row
// byte 1: the high bit of the colour index of each pixel in the row
// The most significant bit holds the leftmost pixel
ByteAddressBuffer TileData : register(t1, RENDER_PASS_REGISTER_SPACE);

// Every constant buffer needs to be 256 byte aligned
// So we try to pack as much data together into 1 buffer
// Layout must match TilemapRenderingMetaData in background_pass.h
cbuffer RenderingMetaData : register(b0, RENDER_PASS_REGISTER_SPACE)
{
  // Render target data
  uint screen_tiles_per_row;        // the number of tiles per tile row on the screen
  uint palette;                     // maps colour indices onto shades, same layout as the Game Boy's rBGP register
  float2 inv_tile_screen_size;      // the inverse of the width of a single tile on the screen

  int2 screen_pixel_offset;         // the extra offset of a tile using vintage pixel size
  float2 inv_pixel_screen_size;     // the inverse size of a single vintage pixel
};

static const uint TILE_SIZE_PX = 8;
static const uint NUM_BITS_PER_BYTE = 8;
static const uint NUM_BYTES_PER_TILE_ROW = 2;
static const uint NUM_BYTES_PER_TILE = TILE_SIZE_PX * NUM_BYTES_PER_TILE_ROW;

// Vertices expected for this shader are meant to spawn the entire screen
// as in, without any transforms, it will cover { 0, 0 } until { 1, 1 } of the window
// This shader transforms the vertex positions to only span the size a single
// tile takes up in the render target

// Convert a index into a 2D coordinate.
uint2 index_to_coord(uint tileIdx, uint width)
{
  uint2 coord;

  coord.x = tileIdx % width;
  coord.y = tileIdx / width;

  return coord;
}

float4 calculate_vertex_position(float2 localPos, uint instanceId)
{
  // Calculate where on the screen the tile needs to go
  // The result holds 2D coordinate as indices
  // eg (x: 1, y: 3) -> tile on the 4th row, at 2nd column
  uint2 screen_tile_coord_idx = index_to_coord(instanceId, screen_tiles_per_row);

  // Calculate the position of this cell, starting from top left
  float2 pos = { -1, 1 }; // start from the top left
  pos.x += localPos.x * inv_tile_screen_size.x; // scale down to position to its size relative to the render target
  pos.x += (screen_tile_coord_idx.x * inv_tile_screen_size.x); // offset the vertex based on the current instance we're rendering
  pos.y += localPos.y * inv_tile_screen_size.y;
  pos.y -= (screen_tile_coord_idx.y * inv_tile_screen_size.y);

  pos.x += screen_pixel_offset.x * inv_pixel_screen_size.x;
  pos.y += screen_pixel_offset.y * inv_pixel_screen_size.y;

  // Offset the position to this position
  return float4(pos, 0.5f, 1.0f);
}

uint load_tile_index(uint instanceId)
{
  // For example:
  // Let's say you have the following ScreenTileIndices
  // +-------+-------+-------+-------+-------+-------+-------+-------+
  // |   10  |   10  |  11   |   11  |   5   |   5   |   5   |   5   |
  // +-------+-------+-------+-------+-------+-------+-------+-------+
  // and you're currently processing a tile instance of idx 1
  // That'd mean you're expecting a final result of tile idx == 10
  // As you're processing a tile which is the 10th tile in the tile data

  // The offset value from which we load needs to be 4 byte aligned.
  // see: https://learn.microsoft.com/en-us/windows/win32/direct3d11/direct3d-11-advanced-stages-cs-resources#byte-address-buffer
  // That's why we load 4 bytes from the lower aligned value based on the instance ID
  // Then we shift it so we get correct byte out and that's what we use as index
  uint tile_idx_offset = instanceId & ~3; // mask away the lower bits, so we're always aligning down to a multiple of 4
  uint result = ScreenTileIndices.Load(tile_idx_offset); // This always loads 4 bytes, not 1 byte

  // Using the above example, we'd expect to have the following
  // tile_idx_offset == 0 (as 1 & ~3 == 0)
  // result == { 10, 10, 11, 11 } == 0x0A0A0B0B <-- array of 4 bytes, 1 index per byte

  uint byte_offset = instanceId & 3; // limit to the value { 0, 1, 2, 3 }
  uint bit_offset = byte_offset * 8;

  // Using the above example, we'd expect to have the following
  // byte_offset == 1 (as 1 & 3 == 1)
  // bit_offset == 1 * 8 == 8

  // Now shift the byte we care about to the front and mask it off
  uint tile_idx = result >> bit_offset;
  tile_idx &= 0x000000FF;

  // Using the above example, we'd expect the following
  // tile_idx == 0x0A0B0B (after shift)
  // tile_idx == 0x0A == 10 (after mask)
  return tile_idx;
}

// Decode the colour index (0-3) of a single pixel of a tile stored in 2bpp format
uint load_color_index(uint tileIdx, uint2 pixel)
{
  // Every pixel row of a tile is 2 bytes, so the row always starts at an even offset
  // Meaning both bytes of the row are always in the same 4 byte aligned word
  uint row_offset = tileIdx * NUM_BYTES_PER_TILE + pixel.y * NUM_BYTES_PER_TILE_ROW;

  // ByteAddressBuffer loads must be 4 byte aligned, so clearing the lowest 2 bits of the offset
  // rounds it down to the start of the 4 byte word holding the row.
  // eg. row_offset 6 -> 6 & ~3 == 4, which loads bytes 4, 5, 6 and 7
  uint word = TileData.Load(row_offset & ~3);

  // row_offset & 3 is where the row starts inside that word, in bytes. Because the row starts at an even offset, that's always 0 or 2.
  // Multiplying by 8 turns it into bits, shifting by that moves the row's 2 bytes down to the lowest 16 bits.
  // Buffers are little-endian, so the byte at the lowest address ends up in the lowest bits.
  // eg. row_offset 6 -> (6 & 3) * 8 == 16, so bytes 6 and 7 are shifted down into bits 0-15
  // The bits above 15 may still hold other data, but they're never read below
  uint row = word >> ((row_offset & 3) * NUM_BITS_PER_BYTE);

  // After the shift, bits 0-7 hold the low bitplane and bits 8-15 hold the high bitplane
  // The leftmost pixel is stored in the most significant bit of each bitplane
  uint bit = (TILE_SIZE_PX - 1) - pixel.x;
  uint low_bit = (row >> bit) & 1;
  uint high_bit = (row >> (NUM_BITS_PER_BYTE + bit)) & 1;

  return (high_bit << 1) | low_bit;
}

struct VertexIn
{
  float2 LocalPos : POSITION;       // The position of the vertex in local space
  float2 Uv : TEXCOORD0;            // The UV of the vertex, ranging from { 0, 0 } top left of the tile to { 1, 1 } bottom right

  uint instanceId : SV_InstanceID;  // The instance the vertex belongs to
};

struct PixelIn
{
  float4 PosH : SV_POSITION;
  float2 TileUv : TEXCOORD0;
  nointerpolation uint TileIdx : TEXCOORD1;
};

PixelIn VSMain(VertexIn vin)
{
  PixelIn vout;

  vout.PosH = calculate_vertex_position(vin.LocalPos, vin.instanceId);
  vout.TileUv = vin.Uv;
  vout.TileIdx = load_tile_index(vin.instanceId);

  return vout;
}

float4 sample_bg_color(uint tileIdx, float2 uv)
{
  // Calculate which pixel of the tile we're drawing
  uint2 pixel = min(uint2(uv * TILE_SIZE_PX), TILE_SIZE_PX - 1);

  // Look up the colour index of the pixel, convert it to a shade using the palette register
  // then look up the colour of that shade in background colour palette 0
  uint color_idx = load_color_index(tileIdx, pixel);
  uint shade = apply_palette_register(palette, color_idx);
  
  return float4(bg_color(0, shade));
}

float4 PSMain(PixelIn pin) : SV_Target
{
  return sample_bg_color(pin.TileIdx, pin.TileUv);
}

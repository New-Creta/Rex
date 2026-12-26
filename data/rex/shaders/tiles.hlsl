// Everything needed to read tiles in the Game Boy's native 2 bits per pixel (2bpp) format.
// Shared by every shader that decodes tiles itself, instead of sampling them from a texture

#ifndef TILES_HLSL
#define TILES_HLSL

static const uint NUM_BITS_PER_BYTE = 8;

// A tile is 8x8 pixels, 2 bits per pixel. Every row of pixels takes up 2 bytes
static const uint TILE_SIZE_PX = 8;
static const uint NUM_BYTES_PER_TILE_ROW = 2;
static const uint NUM_BYTES_PER_TILE = TILE_SIZE_PX * NUM_BYTES_PER_TILE_ROW;

// Load a single byte from a buffer
// Loads always need to be 4 byte aligned, so load the word holding the byte and shift it out
uint load_byte(ByteAddressBuffer buffer, uint offset)
{
  uint word = buffer.Load(offset & ~3);
  return (word >> ((offset & 3) * NUM_BITS_PER_BYTE)) & 0xFF;
}

// Decode the colour index (0-3) of a single pixel of a tile stored in 2bpp format
// tileData: the buffer holding the tiles, the first tile has to start at offset 0
// tileIdx:  the index of the tile in that buffer
// pixel:    the pixel within the tile (0-7), { 0, 0 } is the top left
uint load_color_index(ByteAddressBuffer tileData, uint tileIdx, uint2 pixel)
{
  // Every pixel row of a tile is 2 bytes, so the row always starts at an even offset
  // Meaning both bytes of the row are always in the same 4 byte aligned word
  uint row_offset = tileIdx * NUM_BYTES_PER_TILE + pixel.y * NUM_BYTES_PER_TILE_ROW;

  // ByteAddressBuffer loads must be 4 byte aligned, so clearing the lowest 2 bits of the offset
  // rounds it down to the start of the 4 byte word holding the row.
  // eg. row_offset 6 -> 6 & ~3 == 4, which loads bytes 4, 5, 6 and 7
  // load_byte isn't used here because it returns 1 byte and we need both bytes of the row, this gets them with a single load
  uint word = tileData.Load(row_offset & ~3);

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

#endif

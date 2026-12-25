#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/diagnostics/assert.h"

#include "rex_std/array.h"

namespace rex
{
	namespace gfx
	{
		// The Game Boy's LCD draws a frame from video memory (tiles and tile maps),
		// object attribute memory (sprites) and a handful of registers.
		//
		// Video memory and OAM keep their contents between frames, both on the Game Boy and on the GPU.
		// The game only writes what it wants to change, and only what changed gets uploaded to the GPU again.
		//
		// The registers never live on the GPU as memory. They're set right before a draw, the same way the LCD reads them while drawing.
		// A game can change a register in the middle of a frame (eg. scroll only part of the screen),
		// so a frame is drawn as 1 or more ranges of scanlines, each range with its own registers.

		namespace lcd
		{
			constexpr s32 g_screen_width_px = 160;
			constexpr s32 g_screen_height_px = 144;

			// A tile is 8x8 pixels, 2 bits per pixel
			constexpr s32 g_tile_size_px = 8;
			constexpr s32 g_num_bytes_per_tile = 16;

			// $8000-$97FF holds 384 tiles, split into 3 blocks of 128 tiles (vChars0, vChars1, vChars2)
			constexpr s32 g_num_tiles_per_block = 128;
			constexpr s32 g_num_tile_blocks = 3;
			constexpr s32 g_num_vram_tiles = g_num_tile_blocks * g_num_tiles_per_block;

			// A tile map is 32x32 tile ids (256x256 pixels), there are 2 of them ($9800 and $9C00)
			constexpr s32 g_bg_map_width = 32;
			constexpr s32 g_bg_map_height = 32;
			constexpr s32 g_bg_map_size = g_bg_map_width * g_bg_map_height;
			constexpr s32 g_num_bg_maps = 2;

			// Object attribute memory, 40 sprites of 4 bytes: Y, X, tile, attributes
			constexpr s32 g_num_oam_entries = 40;
			constexpr s32 g_num_bytes_per_oam_entry = 4;
			// Sprite coordinates in OAM are offset, so a sprite can be partially off screen
			constexpr s32 g_oam_y_offset = 16;
			constexpr s32 g_oam_x_offset = 8;

			// OAM attribute bits
			constexpr u8 g_oam_obp1 = 1 << 4;
			constexpr u8 g_oam_hflip = 1 << 5;
			constexpr u8 g_oam_vflip = 1 << 6;
			constexpr u8 g_oam_behind_bg = 1 << 7;
		}

		// The Super Game Boy colours the picture the LCD outputs.
		// Its attribute map holds a palette for every 8x8 pixel area of the screen, picking 1 of 4 colour palettes.
		// The attribute map is fixed to the screen, so it doesn't scroll with the background,
		// and it doesn't know whether a pixel came from the background or a sprite, sprites get the palette of the area they're drawn in.
		namespace sgb
		{
			constexpr s32 g_attribute_map_width = lcd::g_screen_width_px / lcd::g_tile_size_px;   // 20 areas of 8x8 pixels
			constexpr s32 g_attribute_map_height = lcd::g_screen_height_px / lcd::g_tile_size_px; // 18 areas of 8x8 pixels
			constexpr s32 g_attribute_map_size = g_attribute_map_width * g_attribute_map_height;

			// The number of colour palettes an 8x8 pixel area can pick from
			constexpr s32 g_num_palettes = 4;
		}

		// ---------------------------------
		// Video memory, $8000-$9FFF
		// ---------------------------------

		// 8x8 pixels, 2 bits per pixel.
		// Every row of pixels is 2 bytes: the low bits of the row's 8 pixels, followed by their high bits.
		// The leftmost pixel is the most significant bit
		struct Tile
		{
			rsl::array<u8, lcd::g_num_bytes_per_tile> bytes;
		};

		// vChars0 ($8000), vChars1 ($8800) or vChars2 ($9000)
		// Sprites always use vChars0 and vChars1, the background and window use either vChars0 and vChars1 or vChars2 and vChars1 (see rLCDC bit 4)
		struct TileBlock
		{
			rsl::array<Tile, lcd::g_num_tiles_per_block> tiles;
		};

		// vBGMap0 ($9800) or vBGMap1 ($9C00)
		// 32x32 tile ids, row by row, making up a 256x256 pixel picture. The screen shows a 160x144 pixel part of it
		struct TileMap
		{
			rsl::array<u8, lcd::g_bg_map_size> tile_ids;
		};

		struct Vram
		{
			rsl::array<TileBlock, lcd::g_num_tile_blocks> tile_blocks; // $8000-$97FF
			rsl::array<TileMap, lcd::g_num_bg_maps> tile_maps;         // $9800-$9FFF
		};
		static_assert(sizeof(Tile) == lcd::g_num_bytes_per_tile, "A tile must be 16 bytes, the shader relies on it");
		static_assert(sizeof(Vram) == 0x2000, "Video memory must be laid out like the Game Boy's, the shader relies on it");

		// ---------------------------------
		// Object attribute memory, $FE00-$FE9F
		// ---------------------------------
		struct OamEntry
		{
			u8 y;          // screen Y + 16
			u8 x;          // screen X + 8
			u8 tile;       // tile in vChars0 or vChars1
			u8 attributes; // see the OAM attribute bits
		};
		static_assert(sizeof(OamEntry) == lcd::g_num_bytes_per_oam_entry, "An OAM entry must be 4 bytes, the shader relies on it");

		inline bool operator==(const OamEntry& lhs, const OamEntry& rhs)
		{
			return lhs.y == rhs.y && lhs.x == rhs.x && lhs.tile == rhs.tile && lhs.attributes == rhs.attributes;
		}
		inline bool operator!=(const OamEntry& lhs, const OamEntry& rhs)
		{
			return !(lhs == rhs);
		}

		using Oam = rsl::array<OamEntry, lcd::g_num_oam_entries>;

		// ---------------------------------
		// LCD registers
		// ---------------------------------

		// rLCDC ($FF40), LCD control. Every bit switches a part of the LCD on or off, or picks where it reads its data from.
		// The bit fields are listed from bit 0 (the least significant bit) to bit 7.
		// The compiler decides how bit fields are laid out in memory, so use to_byte to get the register as the Game Boy stores it instead of copying the struct's bytes
		struct LcdControl
		{
			// Bit 0: draw the background and the window. When cleared, both are white and only sprites show
			bool bg_window_enable : 1;
			// Bit 1: draw sprites
			bool sprites_enable : 1;
			// Bit 2: sprites are 8x16 pixels instead of 8x8. A tall sprite uses 2 tiles: its tile id with the lowest bit cleared, and the tile after it
			bool tall_sprites : 1;
			// Bit 3: the tile map the background is read from. Cleared: vBGMap0 ($9800), set: vBGMap1 ($9C00)
			bool bg_tile_map_1 : 1;
			// Bit 4: the tiles the background and window tile ids refer to.
			// Set:     tile ids 0-255 are tiles 0-255, so vChars0 and vChars1 ($8000-$8FFF)
			// Cleared: tile ids 0-127 are tiles 256-383 (vChars2, $9000-$97FF) and tile ids 128-255 are tiles 128-255 (vChars1, $8800-$8FFF)
			// Sprites always use vChars0 and vChars1, whatever this bit is
			bool bg_window_use_vchars0 : 1;
			// Bit 5: draw the window on top of the background, at rWX and rWY
			bool window_enable : 1;
			// Bit 6: the tile map the window is read from. Cleared: vBGMap0 ($9800), set: vBGMap1 ($9C00)
			bool window_tile_map_1 : 1;
			// Bit 7: the LCD is on. While it's off the screen is blank and video memory can be written at any time
			bool lcd_enable : 1;

			// The register as the Game Boy stores it, bit 0 in the least significant bit
			constexpr u8 to_byte() const
			{
				return static_cast<u8>(
					  (bg_window_enable      ? 1 << 0 : 0)
					| (sprites_enable        ? 1 << 1 : 0)
					| (tall_sprites          ? 1 << 2 : 0)
					| (bg_tile_map_1         ? 1 << 3 : 0)
					| (bg_window_use_vchars0 ? 1 << 4 : 0)
					| (window_enable         ? 1 << 5 : 0)
					| (window_tile_map_1     ? 1 << 6 : 0)
					| (lcd_enable            ? 1 << 7 : 0));
			}
		};
		static_assert(sizeof(LcdControl) == 1, "rLCDC is a single byte");

		inline bool operator==(const LcdControl& lhs, const LcdControl& rhs)
		{
			return lhs.to_byte() == rhs.to_byte();
		}
		inline bool operator!=(const LcdControl& lhs, const LcdControl& rhs)
		{
			return !(lhs == rhs);
		}

		// rBGP ($FF47), rOBP0 ($FF48) and rOBP1 ($FF49), palette registers.
		// A tile's pixels hold a colour index (0-3). The palette register picks the shade (0 = white, 3 = black) every colour index is drawn with.
		// rBGP is used by the background and window, rOBP0 and rOBP1 by sprites (picked by the sprite's OAM attributes).
		// Sprites never draw colour index 0, it's transparent, so the shade a sprite palette gives colour index 0 doesn't matter.
		// Changing these is how games fade the screen in and out, without touching video memory.
		// The bit fields are listed from bits 0-1 to bits 6-7, use to_byte to get the register as the Game Boy stores it
		struct PaletteRegister
		{
			u8 color0_shade : 2; // bits 0-1
			u8 color1_shade : 2; // bits 2-3
			u8 color2_shade : 2; // bits 4-5
			u8 color3_shade : 2; // bits 6-7

			// Build a palette register from the shade of every colour index.
			// Colour index 3 comes first, the same order as the bits of the register read left to right (and the ldpal macro in the original game).
			// Every shade is 2 bits, anything above that is masked off
			static constexpr PaletteRegister from_shades(u8 color3Shade, u8 color2Shade, u8 color1Shade, u8 color0Shade)
			{
				PaletteRegister palette{};
				palette.color0_shade = static_cast<u8>(color0Shade & 0b11);
				palette.color1_shade = static_cast<u8>(color1Shade & 0b11);
				palette.color2_shade = static_cast<u8>(color2Shade & 0b11);
				palette.color3_shade = static_cast<u8>(color3Shade & 0b11);
				return palette;
			}

			// The register as the Game Boy stores it, colour index 0's shade in the lowest 2 bits
			constexpr u8 to_byte() const
			{
				return static_cast<u8>(color0_shade | color1_shade << 2 | color2_shade << 4 | color3_shade << 6);
			}
		};
		static_assert(sizeof(PaletteRegister) == 1, "A palette register is a single byte");

		inline bool operator==(const PaletteRegister& lhs, const PaletteRegister& rhs)
		{
			return lhs.to_byte() == rhs.to_byte();
		}
		inline bool operator!=(const PaletteRegister& lhs, const PaletteRegister& rhs)
		{
			return !(lhs == rhs);
		}

		// The registers the LCD reads while drawing.
		// These stay on the CPU, they're handed to the shader for every draw
		struct LcdRegisters
		{
			LcdControl lcdc;      // rLCDC
			u8 scy;               // rSCY
			u8 scx;               // rSCX
			u8 wy;                // rWY
			u8 wx;                // rWX
			PaletteRegister bgp;  // rBGP
			PaletteRegister obp0; // rOBP0
			PaletteRegister obp1; // rOBP1
		};

		inline bool operator==(const LcdRegisters& lhs, const LcdRegisters& rhs)
		{
			return lhs.lcdc == rhs.lcdc
				&& lhs.scy == rhs.scy
				&& lhs.scx == rhs.scx
				&& lhs.wy == rhs.wy
				&& lhs.wx == rhs.wx
				&& lhs.bgp == rhs.bgp
				&& lhs.obp0 == rhs.obp0
				&& lhs.obp1 == rhs.obp1;
		}
		inline bool operator!=(const LcdRegisters& lhs, const LcdRegisters& rhs)
		{
			return !(lhs == rhs);
		}

		// A range of scanlines drawn with the same registers.
		// It starts at first_line and runs until the first line of the next range, or the bottom of the screen
		struct LcdLineRange
		{
			s32 first_line;
			LcdRegisters registers;
		};

		// ---------------------------------
		// Super Game Boy
		// ---------------------------------
		// A palette (0-3) for every 8x8 pixel area of the screen, row by row starting at the top left
		using SgbAttributeMap = rsl::array<u8, sgb::g_attribute_map_size>;

		// ---------------------------------
		// Changes
		// ---------------------------------

		// A run of consecutive tiles, OAM entries or tile ids that changed
		struct LcdChangedRange
		{
			s32 first;
			s32 count; // 0 if nothing changed
		};

		// Tracks what changed in an LcdFrame since it was last uploaded to the GPU
		class LcdFrameChanges
		{
		public:
			// Nothing has been uploaded yet, so everything starts out as changed
			LcdFrameChanges();

			void mark_tile(s32 tileIdx);
			void mark_tile_id(s32 mapIdx, s32 row, s32 column);
			void mark_oam_entry(s32 entryIdx);
			void mark_sgb_attributes();
			// Mark everything as changed
			void mark_all();
			// Call once the changes are uploaded
			void clear();

			// The first run of changed tiles, starting the search at a tile. The count is 0 if no tile changed from there on
			LcdChangedRange next_changed_tiles(s32 fromTileIdx = 0) const;
			// The first run of changed OAM entries, starting the search at an entry. The count is 0 if no entry changed from there on
			LcdChangedRange next_changed_oam_entries(s32 fromEntryIdx) const;
			// The columns of a row of a tile map that changed, from the first changed column to the last. The count is 0 if nothing in the row changed
			LcdChangedRange changed_tile_ids(s32 mapIdx, s32 row) const;
			bool sgb_attributes_changed() const;

		private:
			// The first column and one past the last column of a tile map row that changed, equal if nothing changed
			struct RowChanges
			{
				s8 begin;
				s8 end;
			};

			rsl::array<bool, lcd::g_num_vram_tiles> m_tiles;
			rsl::array<RowChanges, lcd::g_num_bg_maps * lcd::g_bg_map_height> m_tile_map_rows;
			rsl::array<bool, lcd::g_num_oam_entries> m_oam_entries;
			bool m_sgb_attributes;
		};

		// ---------------------------------
		// Frame
		// ---------------------------------

		// Everything the LCD needs to draw a frame.
		// Whoever emulates the Game Boy writes into it, the renderer uploads what changed and draws it.
		// Writing a value that's already there isn't a change, so it doesn't get uploaded
		class LcdFrame
		{
		public:
			LcdFrame();

			// ---------------------------------
			// Writing
			// ---------------------------------
			// Write tile data, the offset is in bytes from the start of the first tile block ($8000). Marks the tiles whose bytes changed
			void write_tile_data(s32 offset, const u8* data, s32 size);
			// Set a range of tile data bytes to a single value, the offset is in bytes from the start of the first tile block ($8000)
			void fill_tile_data(s32 offset, u8 value, s32 size);
			// Write tile ids into a tile map, the offset is in tiles from the start of the tile map
			void write_tile_ids(s32 mapIdx, s32 offset, const u8* tileIds, s32 count);
			// Set a range of a tile map to a single tile id, the offset is in tiles from the start of the tile map
			void fill_tile_ids(s32 mapIdx, s32 offset, u8 tileId, s32 count);
			// Write OAM entries, starting at an entry
			void write_oam(s32 firstEntryIdx, const OamEntry* entries, s32 count);
			// Set the palette of an 8x8 pixel area of the screen in the Super Game Boy's attribute map
			void write_sgb_attribute(s32 areaIdx, u8 palette);
			// Colour the frame with a Super Game Boy, using the attribute map
			void set_sgb_enabled(bool enabled);
			// Set the registers of the next frame. The first range has to start at scanline 0, the others in increasing order
			void set_line_ranges(const LcdLineRange* ranges, s32 count);

			// ---------------------------------
			// Reading
			// ---------------------------------
			const Vram& vram() const;
			const Oam& oam() const;
			const SgbAttributeMap& sgb_attributes() const;
			bool is_sgb_enabled() const;
			s32 num_line_ranges() const;
			const LcdLineRange& line_range(s32 idx) const;

			// What changed since the renderer last uploaded the frame
			const LcdFrameChanges& changes() const;
			LcdFrameChanges& changes();

		private:
			Vram m_vram;
			Oam m_oam;
			SgbAttributeMap m_sgb_attributes;
			bool m_sgb_enabled;

			rsl::array<LcdLineRange, lcd::g_screen_height_px> m_line_ranges;
			s32 m_num_line_ranges;

			LcdFrameChanges m_changes;
		};
	}
}

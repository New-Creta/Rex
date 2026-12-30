#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/engine/types_2d.h"
#include "rex_engine/diagnostics/assert.h"

#include "rex_std/array.h"

namespace rex
{
	namespace gfx
	{
		// LCD stands for Liquid Crystal Display, the type of screen the Game Boy has.
		// The original games use the name for the screen and the hardware that draws to it, and so do we.
		//
		// The Game Boy's LCD draws a frame from video memory (tiles and tile maps),
		// object attribute memory (OAM, the sprites) and a handful of registers.
		//
		// Video memory and OAM keep their contents between frames, so the game only writes what it wants to change.
		// All of it gets uploaded to the GPU every frame, whether it changed or not. See LcdPass for why.
		//
		// The registers never live on the GPU as memory. They're set right before a draw, the same way the LCD reads them while drawing.
		// There's a single set of registers for the entire frame. A game can change scx in the middle of a frame (eg. to scroll only part of the screen),
		// which gets stored separately, as the scanline it was changed at and its new value.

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
			constexpr s32 g_tile_data_size = g_num_vram_tiles * g_num_bytes_per_tile;

			// A tile map is 32x32 tile ids (256x256 pixels), there are 2 of them ($9800 and $9C00)
			constexpr s32 g_bg_map_width = 32;
			constexpr s32 g_bg_map_height = 32;
			constexpr s32 g_bg_map_size = g_bg_map_width * g_bg_map_height;
			constexpr s32 g_num_bg_maps = 2;

			// $8000-$9FFF, the tile data followed by the tile maps
			constexpr s32 g_vram_size = g_tile_data_size + g_num_bg_maps * g_bg_map_size;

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
			rsl::array<TileID, lcd::g_bg_map_size> tile_ids;
		};

		struct Vram
		{
			rsl::array<TileBlock, lcd::g_num_tile_blocks> tile_blocks; // $8000-$97FF
			rsl::array<TileMap, lcd::g_num_bg_maps> tile_maps;         // $9800-$9FFF
		};
		static_assert(sizeof(Tile) == lcd::g_num_bytes_per_tile, "A tile must be 16 bytes, the shader relies on it");
		static_assert(sizeof(Vram) == lcd::g_vram_size, "Video memory must be laid out like the Game Boy's, the shader relies on it");

		// ---------------------------------
		// Object attribute memory, $FE00-$FE9F
		// ---------------------------------
		struct OamEntry
		{
			u8 y;          // screen Y + 16
			u8 x;          // screen X + 8
			TileID tile;   // tile in vChars0 or vChars1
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
		struct LcdControlRegister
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
		static_assert(sizeof(LcdControlRegister) == 1, "rLCDC is a single byte");

		inline bool operator==(const LcdControlRegister& lhs, const LcdControlRegister& rhs)
		{
			return lhs.to_byte() == rhs.to_byte();
		}
		inline bool operator!=(const LcdControlRegister& lhs, const LcdControlRegister& rhs)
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
		// These stay on the CPU, they're handed to the shader for every draw.
		// The name of every register in the original games' code is mentioned first
		struct LcdRegisters
		{
			// rLCDC: what the LCD draws and where it reads its data from, see LcdControlRegister
			LcdControlRegister lcdc;
			// rSCY, background scroll Y: the row of the 256x256 pixel background tile map that's shown at the top of the screen. Wraps around
			u8 scy;
			// rSCX, background scroll X: the column of the 256x256 pixel background tile map that's shown at the left of the screen. Wraps around.
			// This is the value the frame starts with, use Lcd::write_scx_at_line to change it for the scanlines further down
			u8 scx;
			// rWY, window Y: the screen row the top of the window is at. The window covers the screen from here to the bottom, 144 or more hides it
			u8 wy;
			// rWX, window X + 7: the screen column the left of the window is at, plus 7. 7 puts the window at the left edge of the screen, 167 or more hides it
			u8 wx;
			// rBGP: the shades of the background and window's colour indices, see PaletteRegister
			PaletteRegister bg_palette;
			// rOBP0: the shades of the colour indices of sprites using sprite palette 0
			PaletteRegister obj_palette0;
			// rOBP1: the shades of the colour indices of sprites using sprite palette 1
			PaletteRegister obj_palette1;
		};

		// A change of scx in the middle of a frame.
		// The new value is used from this scanline down to the next change, or the bottom of the screen
		struct LcdScxWrite
		{
			u8 line;
			u8 scx;
		};

		// ---------------------------------
		// Super Game Boy
		// ---------------------------------
		// A palette (0-3) for every 8x8 pixel area of the screen, row by row starting at the top left
		using SgbAttributeMap = rsl::array<u8, sgb::g_attribute_map_size>;

		// ---------------------------------
		// Memory
		// ---------------------------------

		// All the memory the LCD reads from while drawing.
		// It's copied to the GPU as a single block of bytes, so the shader reads it with exactly this layout.
		// Every member is made up of bytes only, so there's no padding in between them
		struct LcdMemory
		{
			Vram vram;
			Oam oam;
			SgbAttributeMap sgb_attributes;
		};
		static_assert(sizeof(LcdMemory) == sizeof(Vram) + sizeof(Oam) + sizeof(SgbAttributeMap), "The LCD's memory can't have padding, the shader relies on it");

		// ---------------------------------
		// LCD
		// ---------------------------------

		// The Game Boy's LCD: video memory, OAM, the registers and the Super Game Boy's attribute map, everything needed to draw a frame.
		// The game writes to it and the renderer uploads and draws it (see LcdPass). 
		//
		// Everything is written through functions instead of handing out the memory, so every write gets checked to stay within bounds.
		// Video memory is addressed with offsets in bytes from its start, so $8000 on the Game Boy is offset 0x0000 and $9FFF is offset 0x1FFF
		class Lcd
		{
		public:
			Lcd();

			// Call before writing a new frame. Memory and registers keep their contents,
			// only the changes write_scx_at_line made to the previous frame are dropped.
			// This isn't done once a frame is drawn, because the same frame gets drawn multiple times
			// if the display refreshes faster than the game runs
			void begin_frame();

			// ---------------------------------
			// Video memory
			// ---------------------------------
			// Write tile data, the offset has to be within the tile data: 0x0000-0x17FF
			void write_tile_data(s32 offsetInVram, const u8* data, s32 size);
			// Set a range of tile data bytes to a single value, the offset has to be within the tile data: 0x0000-0x17FF
			void fill_tile_data(s32 offsetInVram, u8 value, s32 size);
			// Write tile ids into the tile maps, the offset has to be within the tile maps: 0x1800-0x1FFF.
			// The second tile map directly follows the first one, so this can run from one into the other
			void write_tile_ids(s32 offsetInVram, const TileID* tileIds, s32 count);
			// Set a range of the tile maps to a single tile id, the offset has to be within the tile maps: 0x1800-0x1FFF
			void fill_tile_ids(s32 offsetInVram, TileID tileId, s32 count);
			// Set all of video memory to 0, both the tile data and the tile maps
			void clear_vram();

			// ---------------------------------
			// OAM
			// ---------------------------------
			// The 40 sprites the LCD draws, every entry index has to be 0-39
			OamEntry oam_entry(s32 entryIdx) const;
			// Overwrite an entry
			void write_oam_entry(s32 entryIdx, const OamEntry& entry);
			// Change the Y of an entry, keeping the rest. Y 160 or more puts the sprite below the screen
			void write_oam_entry_y(s32 entryIdx, u8 y);
			// Change the X and Y of an entry, keeping its tile and attributes
			void write_oam_entry_position(s32 entryIdx, u8 x, u8 y);
			// Move an entry by a number of pixels. X and Y are bytes, so they wrap around
			void translate_oam_entry(s32 entryIdx, s32 dx, s32 dy);
			// Copy a number of entries to another index, the source and destination are allowed to overlap
			void copy_oam_entries(s32 dstEntryIdx, s32 srcEntryIdx, s32 count);
			// Set every entry to 0, which puts the sprites above the screen
			void clear_sprites();
			// Move every sprite below the screen, keeping the rest of its entry
			void hide_sprites();

			// ---------------------------------
			// Super Game Boy
			// ---------------------------------
			// Colour the frame with a Super Game Boy, using the attribute map
			void enable_sgb();
			void disable_sgb();
			// Set the palette of an 8x8 pixel area of the screen in the Super Game Boy's attribute map.
			// x and y are not screen pixels, they count 8x8 pixel areas: x is 0-19 and y is 0-17, (0, 0) is the area at the top left of the screen.
			// The area at (x, y) covers screen pixels (x * 8, y * 8) up to and including (x * 8 + 7, y * 8 + 7)
			void write_sgb_attribute(s32 x, s32 y, u8 palette);

			// ---------------------------------
			// Registers
			// ---------------------------------
			// Replace the registers, they keep their values between frames.
			// To change some of them: copy the current ones with registers(), change the copy and set it back.
			// Don't call the functions below in between getting the registers and setting them back, their changes would get overwritten
			void set_registers(LcdRegisters registers);
			// Set the pixel of the background shown at the left edge of the screen
			void set_bg_scroll_x(u8 scx);
			// Set the pixel of the background shown at the top of the screen
			void set_bg_scroll_y(u8 scy);
			// Scroll the background by a number of pixels. The scroll is a byte and the background is 256 pixels wide and high, so it wraps around
			void scroll_bg_x(s32 dx);
			void scroll_bg_y(s32 dy);
			// Set the scanline the top of the window is at.
			// The window covers the screen from that scanline down to the bottom, see hide_window to not show it at all
			void set_window_y(u8 wy);
			// Move the window below the screen so none of it is drawn.
			// The screen's scanlines are 0-143, so a window starting at scanline 144 covers nothing.
			// This doesn't turn the window off in lcdc, so set_window_y is all that's needed to show it again
			void hide_window();
			// Turn the LCD off or on, nothing is drawn while it's off
			void disable_lcd();
			void enable_lcd();
			// Change scx from a scanline downwards, up to the next scanline with a change or the bottom of the screen.
			// This only affects the current frame and doesn't change the scx in the registers.
			// The changes can be made in any order. Changing the same scanline again replaces its previous value,
			// changes made to other scanlines earlier in the frame stay
			void write_scx_at_line(s32 line, u8 scx);

			// ---------------------------------
			// Reading
			// ---------------------------------
			// Video memory, OAM and the Super Game Boy's attribute map
			const LcdMemory& memory() const;
			bool is_sgb_enabled() const;
			// The registers the frame starts with at the top of the screen. Use set_registers to change them
			LcdRegisters registers() const;
			// The changes of scx in the middle of the frame, from top to bottom. There's at most 1 per scanline
			s32 num_scx_overrides() const;
			LcdScxWrite scx_override(s32 idx) const;

		private:
			// Video memory as 1 array of bytes. The tile blocks and tile maps directly follow each other, see Vram
			u8* vram_bytes();

		private:
			LcdMemory m_memory;
			LcdRegisters m_registers;

			rsl::array<LcdScxWrite, lcd::g_screen_height_px> m_scx_writes;
			s32 m_num_scx_writes;
			
			bool m_sgb_enabled;
		};
	}
}

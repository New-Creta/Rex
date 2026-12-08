#include "pokemon/system/hardware.h"

#include "rex_engine/diagnostics/assert.h"

#include "rex_std/algorithm.h"

namespace pokemon
{
	namespace
	{
		constexpr u16 g_vram_start = 0x8000;
		constexpr u16 g_bg_maps_start = 0x9800;
		constexpr u16 g_vram_end = 0xA000;

		// AutoBgMapTransfer copies a third of the screen every frame
		constexpr s32 g_num_rows_per_transfer = 6;

		// Convert a character to its tile id, see constants/charmap.asm
		u8 char_to_tile(char c)
		{
			if (c >= 'A' && c <= 'Z') return static_cast<u8>(0x80 + (c - 'A'));
			if (c >= 'a' && c <= 'z') return static_cast<u8>(0xA0 + (c - 'a'));
			if (c == ' ') return chars::space;

			REX_ASSERT("Character '{}' is not in the charmap", c);
			return chars::space;
		}
	}

	Hardware::Hardware()
		: rLCDC(0)
		, rSCY(0)
		, rSCX(0)
		, rWY(0)
		, rWX(0)
		, rBGP(0)
		, rOBP0(0)
		, rOBP1(0)
		, hSCX(0)
		, hSCY(0)
		, hWY(0)
		, hAutoBGTransferEnabled(false)
		, hAutoBGTransferDest(vram::vBGMap0)
		, hAutoBGTransferPortion(0)
		, wShadowOAM()
		, wTileMap()
		, wTileMapBackup()
		, wTileMapBackup2()
		, m_lcd()
		, m_lcd_changes()
		, m_raster_writes()
		, m_frame_start_scx(0)
	{
		wShadowOAM.fill(0);
		wTileMap.fill(0);
		wTileMapBackup.fill(0);
		wTileMapBackup2.fill(0);

		// Written directly, as the entire frame starts out marked as changed anyway
		m_lcd.tile_data.fill(0);
		m_lcd.bg_maps.fill(0);
		m_lcd.oam.fill(0);
		m_lcd.sgb_attributes.fill(0);
		m_lcd.sgb_enabled = 0;
		end_frame();
	}

	// ---------------------------------
	// Memory access
	// ---------------------------------
	u8* Hardware::coord(s32 x, s32 y)
	{
		REX_ASSERT_X(x >= 0 && x < constants::g_screen_width_in_tiles && y >= 0 && y < constants::g_screen_height_in_tiles, "Coordinate ({}, {}) is outside of the screen", x, y);
		return wTileMap.data() + y * constants::g_screen_width_in_tiles + x;
	}

	u8* Hardware::shadow_oam_sprite(s32 spriteIdx)
	{
		return wShadowOAM.data() + spriteIdx * rex::gfx::lcd::g_num_bytes_per_oam_entry;
	}

	void Hardware::copy_video_data(u16 dst, const u8* src, s32 numBytes)
	{
		// Tile data and background maps are separate sections of the LcdFrame, so copy byte by byte
		for (s32 i = 0; i < numBytes; ++i)
		{
			write_vram(static_cast<u16>(dst + i), src[i]);
		}
	}
	void Hardware::fill_video_data(u16 dst, u8 value, s32 numBytes)
	{
		for (s32 i = 0; i < numBytes; ++i)
		{
			write_vram(static_cast<u16>(dst + i), value);
		}
	}

	void Hardware::write_scx_at_line(u8 line, u8 value)
	{
		m_raster_writes.push_back(RasterWrite{ line, value });
		rSCX = value;
	}

	// ---------------------------------
	// Super Game Boy
	// ---------------------------------
	void Hardware::enable_sgb()
	{
		// The enabled flag follows the attribute map
		const u32 enabled = 1;
		write_lcd(rex::gfx::LcdFrameSection::Sgb, static_cast<s32>(sizeof(m_lcd.sgb_attributes)), &enabled, static_cast<s32>(sizeof(enabled)));
	}

	void Hardware::set_sgb_attribute(s32 x, s32 y, u8 palette)
	{
		REX_ASSERT_X(x >= 0 && x < rex::gfx::sgb::g_attribute_map_width && y >= 0 && y < rex::gfx::sgb::g_attribute_map_height, "Cell ({}, {}) is outside of the attribute map", x, y);
		write_lcd(rex::gfx::LcdFrameSection::Sgb, y * rex::gfx::sgb::g_attribute_map_width + x, &palette, 1);
	}

	// ---------------------------------
	// Frame
	// ---------------------------------
	void Hardware::vblank()
	{
		// home/vblank.asm
		rSCX = hSCX;
		rSCY = hSCY;
		rWY = hWY;
		m_frame_start_scx = rSCX;

		auto_bg_map_transfer();

		// hDMARoutine: copy the shadow OAM into OAM
		write_lcd(rex::gfx::LcdFrameSection::Oam, 0, wShadowOAM.data(), static_cast<s32>(wShadowOAM.size()));

		m_raster_writes.clear();
	}

	void Hardware::end_frame()
	{
		// rSCX could've been changed mid frame, the frame starts with the value copied from hSCX during vblank
		const u8 frame_scx = m_frame_start_scx;

		// Build the registers of every scanline first, so only the ones that differ from the previous frame get marked as changed
		decltype(m_lcd.line_registers) line_registers;
		for (s32 line = 0; line < rex::gfx::lcd::g_screen_height_px; ++line)
		{
			rex::gfx::LcdLineRegisters& regs = line_registers[line];
			regs.lcdc = rLCDC;
			regs.scy = rSCY;
			regs.scx = frame_scx;
			regs.wy = rWY;
			regs.wx = rWX;
			regs.bgp = rBGP;
			regs.obp0 = rOBP0;
			regs.obp1 = rOBP1;
		}

		// Writes to rSCX made in the middle of the frame apply from their scanline onwards
		for (const RasterWrite& write : m_raster_writes)
		{
			for (s32 line = write.line; line < rex::gfx::lcd::g_screen_height_px; ++line)
			{
				line_registers[line].scx = write.scx;
			}
		}

		write_lcd(rex::gfx::LcdFrameSection::LineRegisters, 0, line_registers.data(), static_cast<s32>(sizeof(line_registers)));
	}

	const rex::gfx::LcdFrame& Hardware::lcd() const
	{
		return m_lcd;
	}
	rex::gfx::LcdFrameChanges& Hardware::lcd_changes()
	{
		return m_lcd_changes;
	}

	void Hardware::write_vram(u16 address, u8 value)
	{
		REX_ASSERT_X(address >= g_vram_start && address < g_vram_end, "Address {} is not in video memory", address);

		if (address < g_bg_maps_start)
		{
			write_lcd(rex::gfx::LcdFrameSection::TileData, address - g_vram_start, &value, 1);
		}
		else
		{
			write_lcd(rex::gfx::LcdFrameSection::BgMaps, address - g_bg_maps_start, &value, 1);
		}
	}

	void Hardware::write_lcd(rex::gfx::LcdFrameSection section, s32 offset, const void* data, s32 size)
	{
		const rex::gfx::LcdFrameRange bounds = rex::gfx::lcd_frame_section(section);
		REX_ASSERT_X(offset >= 0 && size >= 0 && offset + size <= bounds.size, "Writing outside of LcdFrame section {}", static_cast<s32>(section));

		u8* dst = reinterpret_cast<u8*>(&m_lcd) + bounds.offset + offset;
		const u8* src = static_cast<const u8*>(data);

		// Writing a value that's already there doesn't change anything, so it doesn't need uploading
		s32 first_changed = -1;
		s32 last_changed = -1;
		for (s32 i = 0; i < size; ++i)
		{
			if (dst[i] != src[i])
			{
				dst[i] = src[i];
				first_changed = first_changed < 0 ? i : first_changed;
				last_changed = i;
			}
		}

		if (first_changed >= 0)
		{
			m_lcd_changes.mark(section, offset + first_changed, last_changed - first_changed + 1);
		}
	}

	void Hardware::auto_bg_map_transfer()
	{
		// home/vcopy.asm: copy a third of wTileMap into the background map every frame
		if (!hAutoBGTransferEnabled)
		{
			return;
		}

		const s32 first_row = hAutoBGTransferPortion * g_num_rows_per_transfer;
		for (s32 row = first_row; row < first_row + g_num_rows_per_transfer; ++row)
		{
			const u16 dst = static_cast<u16>(hAutoBGTransferDest + row * g_bg_map_width);
			copy_video_data(dst, coord(0, row), constants::g_screen_width_in_tiles);
		}

		hAutoBGTransferPortion = (hAutoBGTransferPortion + 1) % 3;
	}

	// ---------------------------------
	// Home routines
	// ---------------------------------
	void Hardware::clear_screen()
	{
		wTileMap.fill(chars::space);
	}

	void Hardware::clear_sprites()
	{
		wShadowOAM.fill(0);
	}

	void Hardware::hide_sprites()
	{
		for (s32 i = 0; i < rex::gfx::lcd::g_num_oam_entries; ++i)
		{
			*shadow_oam_sprite(i) = 160;
		}
	}

	void Hardware::clear_vram()
	{
		fill_video_data(g_vram_start, 0, g_vram_end - g_vram_start);
	}

	void Hardware::clear_bg_map(u16 address)
	{
		fill_video_data(address, chars::space, rex::gfx::lcd::g_bg_map_size);
	}

	void Hardware::disable_lcd()
	{
		rLCDC &= ~rex::gfx::lcd::g_lcdc_enable;
	}

	void Hardware::enable_lcd()
	{
		rLCDC |= rex::gfx::lcd::g_lcdc_enable;
	}

	void Hardware::gb_pal_normal()
	{
		rBGP = 0b11100100;
		rOBP0 = 0b11010000;
	}

	void Hardware::gb_pal_white_out()
	{
		rBGP = 0;
		rOBP0 = 0;
		rOBP1 = 0;
	}

	void Hardware::load_gb_pal()
	{
		// FadePal4, home/fade.asm
		rBGP = 0b11100100;
		rOBP0 = 0b11010000;
		rOBP1 = 0b11100000;
	}

	void Hardware::save_screen_tiles_to_buffer1()
	{
		wTileMapBackup = wTileMap;
	}

	void Hardware::save_screen_tiles_to_buffer2()
	{
		wTileMapBackup2 = wTileMap;
	}

	void Hardware::load_screen_tiles_from_buffer1()
	{
		wTileMap = wTileMapBackup;
		hAutoBGTransferEnabled = true;
	}

	void Hardware::load_screen_tiles_from_buffer2()
	{
		wTileMap = wTileMapBackup2;
		hAutoBGTransferEnabled = true;
	}

	void Hardware::place_string(u8* dst, rsl::string_view text)
	{
		u8* line_start = dst;
		for (char c : text)
		{
			if (c == '\n')
			{
				line_start += 2 * constants::g_screen_width_in_tiles;
				dst = line_start;
				continue;
			}

			*dst++ = char_to_tile(c);
		}
	}

	void Hardware::text_box_border(u8* dst, s32 height, s32 width)
	{
		auto place_row = [&](u8* row, u8 left, u8 middle, u8 right)
			{
				row[0] = left;
				for (s32 i = 1; i <= width; ++i)
				{
					row[i] = middle;
				}
				row[width + 1] = right;
			};

		place_row(dst, chars::box_top_left, chars::box_horizontal, chars::box_top_right);
		for (s32 row = 1; row <= height; ++row)
		{
			place_row(dst + row * constants::g_screen_width_in_tiles, chars::box_vertical, chars::space, chars::box_vertical);
		}
		place_row(dst + (height + 1) * constants::g_screen_width_in_tiles, chars::box_bottom_left, chars::box_horizontal, chars::box_bottom_right);
	}
}

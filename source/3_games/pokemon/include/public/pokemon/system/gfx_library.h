#pragma once

#include "rex_engine/gfx/core/tiles_2bpp.h"
#include "rex_engine/gfx/rendering/lcd.h"

#include "rex_std/string.h"
#include "rex_std/string_view.h"
#include "rex_std/unordered_map.h"
#include "rex_std/vector.h"

namespace pokemon
{
	// Loads graphics in the Game Boy's 2bpp format, ready to be copied into video memory.
	// Most graphics are plain row major images, the ones that aren't are listed in gfx/gfx.json
	// together with how they need to be converted. This mirrors the rules in the original game's Makefile.
	class GfxLibrary
	{
	public:
		GfxLibrary();

		// Load a png as 2bpp tiles, applying the conversion options for it
		rsl::vector<u8> load(rsl::string_view path, s32* outWidthInTiles = nullptr, s32* outHeightInTiles = nullptr) const;

		// Load a png and copy it into video memory as tile data, returning the number of tiles copied.
		// dstOffsetInVram is in bytes from the start of video memory, see the vram namespace in hardware.h
		s32 load_into_vram(rex::gfx::Lcd& lcd, u16 dstOffsetInVram, rsl::string_view path) const;

	private:
		rsl::unordered_map<rsl::string, rex::Tiles2bppOptions> m_options;
	};
}

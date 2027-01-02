#include "pokemon/system/home_routines.h"

#include "pokemon/constants/render_constants.h"
#include "pokemon/system/vram.h"

#include "rex_engine/diagnostics/assert.h"

namespace pokemon
{
	void clear_bg_map(rex::gfx::Lcd& lcd, u16 dstOffsetInVram)
	{
		REX_ASSERT_X(dstOffsetInVram == vram::vBGMap0 || dstOffsetInVram == vram::vBGMap1, "Offset {:#06x} isn't the start of a tile map", dstOffsetInVram);
		lcd.fill_tile_ids(dstOffsetInVram, constants::chars::space, rex::gfx::lcd::g_bg_map_size);
	}
}

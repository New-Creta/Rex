#pragma once

#include "rex_engine/engine/defines.h"
#include "rex_engine/engine/types.h"

namespace pokemon
{
	// Joypad buttons, see constants/input_constants.asm
	// These are unsigned as D_DOWN is the 8th bit, which doesn't fit in a signed byte
	const u8 BIT_A_BUTTON = 0;
	const u8 BIT_B_BUTTON = 1;
	const u8 BIT_SELECT		= 2;
	const u8 BIT_START		= 3;
	const u8 BIT_D_RIGHT	= 4;
	const u8 BIT_D_LEFT		= 5;
	const u8 BIT_D_UP			= 6;
	const u8 BIT_D_DOWN		= 7;

	const u8 NO_INPUT = 0;
	const u8 A_BUTTON = BIT(BIT_A_BUTTON);
	const u8 B_BUTTON = BIT(BIT_B_BUTTON);
	const u8 SELECT		= BIT(BIT_SELECT);
	const u8 START		= BIT(BIT_START);
	const u8 D_RIGHT	= BIT(BIT_D_RIGHT);
	const u8 D_LEFT		= BIT(BIT_D_LEFT);
	const u8 D_UP			= BIT(BIT_D_UP);
	const u8 D_DOWN		= BIT(BIT_D_DOWN);
}

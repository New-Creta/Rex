#pragma once

#include "rex_engine/engine/types.h"

#include "pokemon/constants/input_constants.h"

#include "rex_engine/assets/input_mapping.h"

#include "rex_std/array.h"
#include "rex_std/string_view.h"

namespace pokemon
{
	// The Game Boy's joypad. Which keys map onto which button is defined in data (inputs/joypad.json).
	// Buttons use the bits from input_constants.h
	// Like the original game, the buttons are only read when the game polls them,
	// so "pressed" means pressed since the last poll.
	// The joypad receives input from the moment it's created until it's destroyed
	class Joypad
	{
	public:
		Joypad();
		Joypad(const Joypad&) = delete;
		Joypad(Joypad&&) = delete;
		~Joypad();

		Joypad& operator=(const Joypad&) = delete;
		Joypad& operator=(Joypad&&) = delete;

		// Joypad: read the buttons
		void poll();

		// hJoyHeld: buttons held down at the last poll
		u8 held() const;
		// hJoyPressed: buttons that got pressed between the last 2 polls
		u8 pressed() const;

	private:
		// Binds the press and release actions of a button. The names must match the ones in inputs/joypad.json
		void bind(rsl::string_view downAction, rsl::string_view upAction, u8 bit);

	private:
		// Updated by input events, read in poll()
		u8 m_buttons_down;

		u8 m_held;
		u8 m_pressed;

		// A press and a release binding for each of the 8 buttons
		static constexpr s32 s_max_input_bindings = 16;
		rsl::array<rex::InputBindingHandle, s_max_input_bindings> m_input_bindings;
		s32 m_num_input_bindings;
	};
}

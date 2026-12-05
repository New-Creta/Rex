#include "pokemon/system/joypad.h"

#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/engine/asset_db.h"

#include "rex_std/string.h"

namespace pokemon
{
	namespace
	{
		rex::InputMapping* g_joypad_mapping = nullptr;
	}

	Joypad::Joypad()
		: m_buttons_down(0)
		, m_held(0)
		, m_pressed(0)
	{
		g_joypad_mapping = rex::asset_db::instance()->load<rex::InputMapping>("Pokemon/inputs/joypad.json");

		bind("a", A_BUTTON);
		bind("b", B_BUTTON);
		bind("select", SELECT);
		bind("start", START);
		bind("right", D_RIGHT);
		bind("left", D_LEFT);
		bind("up", D_UP);
		bind("down", D_DOWN);
	}

	void Joypad::poll()
	{
		const u8 last_held = m_held;
		m_held = m_buttons_down;
		m_pressed = m_held & ~last_held;
	}

	u8 Joypad::held() const
	{
		return m_held;
	}

	u8 Joypad::pressed() const
	{
		return m_pressed;
	}

	void Joypad::bind(const char* button, u8 bit)
	{
		rsl::string down_action(button);
		down_action += "_down";
		rsl::string up_action(button);
		up_action += "_up";

		g_joypad_mapping->bind_action(down_action, [this, bit](const rex::KeyState&) { m_buttons_down |= bit; });
		g_joypad_mapping->bind_action(up_action, [this, bit](const rex::KeyState&) { m_buttons_down &= ~bit; });
	}
}

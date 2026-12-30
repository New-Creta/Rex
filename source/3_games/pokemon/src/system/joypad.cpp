#include "pokemon/system/joypad.h"

#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/diagnostics/assert.h"
#include "rex_engine/engine/asset_db.h"
#include "rex_engine/input/active_input_mappings.h"

#include "rex_std/string_view.h"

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
		, m_input_bindings()
		, m_num_input_bindings(0)
	{
		g_joypad_mapping = rex::asset_db::instance()->load<rex::InputMapping>("Pokemon/inputs/joypad.json");

		bind("a_down",      "a_up",      A_BUTTON);
		bind("b_down",      "b_up",      B_BUTTON);
		bind("select_down", "select_up", SELECT);
		bind("start_down",  "start_up",  START);
		bind("right_down",  "right_up",  D_RIGHT);
		bind("left_down",   "left_up",   D_LEFT);
		bind("up_down",     "up_up",     D_UP);
		bind("down_down",   "down_up",   D_DOWN);

		rex::active_input_mappings::instance()->add("joypad", g_joypad_mapping);
	}

	Joypad::~Joypad()
	{
		rex::active_input_mappings::instance()->remove(g_joypad_mapping);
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

	void Joypad::bind(rsl::string_view downAction, rsl::string_view upAction, u8 bit)
	{
		REX_ASSERT_X(m_num_input_bindings + 2 <= s_max_input_bindings, "Too many joypad bindings, increase s_max_input_bindings");

		m_input_bindings[m_num_input_bindings++] = g_joypad_mapping->bind_action(downAction, [this, bit](const rex::KeyState&) { m_buttons_down |= bit; });
		m_input_bindings[m_num_input_bindings++] = g_joypad_mapping->bind_action(upAction, [this, bit](const rex::KeyState&) { m_buttons_down &= ~bit; });
	}
}

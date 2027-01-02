#include "rex_engine/input/input_state.h"

#include "rex_engine/diagnostics/log.h"

#include "rex_engine/event_system/event_system.h"
#include "rex_engine/event_system/events/input/key_down.h"
#include "rex_engine/event_system/events/input/key_up.h"
#include "rex_engine/event_system/events/input/os_key_down.h"
#include "rex_engine/event_system/events/input/os_key_up.h"
#include "rex_engine/event_system/events/window/window_deactivated.h"

#include "rex_engine/engine/engine.h"

namespace rex
{
	DEFINE_LOG_CATEGORY(LogInputState);

	InputState::InputState()
	{
		event_system::instance()->subscribe<OSKeyDown>([this](const OSKeyDown& ev) { on_os_key_down(ev); });
		event_system::instance()->subscribe<OSKeyUp>([this](const OSKeyUp& ev) { on_os_key_up(ev); });
		event_system::instance()->subscribe<WindowDeactivated>([this](const WindowDeactivated& /*ev*/) { release_all_keys(); });
	}

	void InputState::tick()
	{
		auto key_state_it = m_key_states.begin();
		while (key_state_it != m_key_states.end())
		{
			const KeyCode key = key_state_it->key;
			s32& num_ticks_pressed = key_state_it->value;
			const bool is_released = num_ticks_pressed < 0;

			if (is_released)
			{
				event_system::instance()->enqueue_event(KeyUp(key));

				// Erasing returns the key state after the erased one, so the loop can continue from there
				key_state_it = m_key_states.erase(key_state_it);
			}
			else
			{
				event_system::instance()->enqueue_event(KeyDown(key, num_ticks_pressed));
				++num_ticks_pressed;

				++key_state_it;
			}
		}
	}

	void InputState::on_os_key_down(const OSKeyDown& ev)
	{
		if (!m_key_states.contains(ev.key()))
		{
			m_key_states[ev.key()] = 0;
		}
	}
	void InputState::on_os_key_up(const OSKeyUp& ev)
	{
		m_key_states[ev.key()] = -1;
	}
	void InputState::release_all_keys()
	{
		// Marking the keys as released sends out their key up events on the next tick, like a normal release
		for (auto& [key, num_ticks_pressed] : m_key_states)
		{
			num_ticks_pressed = -1;
		}
	}

}
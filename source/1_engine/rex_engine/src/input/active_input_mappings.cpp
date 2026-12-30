#include "rex_engine/input/active_input_mappings.h"

#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/input/key_state.h"

#include "rex_engine/event_system/events/input/key_down.h"
#include "rex_engine/event_system/events/input/key_up.h"

#include "rex_std/algorithm.h"

namespace rex
{
	ActiveInputMappings::ActiveInputMappings()
		: m_mappings()
		, m_key_down_subscription(event_system::instance()->subscribe<KeyDown>([this](const KeyDown& ev) { on_key_down(ev); }))
		, m_key_up_subscription(event_system::instance()->subscribe<KeyUp>([this](const KeyUp& ev) { on_key_up(ev); }))
		, m_is_dispatching(false)
	{
	}

	ActiveInputMappings::~ActiveInputMappings()
	{
		event_system::instance()->remove_subscription(m_key_down_subscription);
		event_system::instance()->remove_subscription(m_key_up_subscription);
	}

	void ActiveInputMappings::add(InputMapping* mapping)
	{
		if (mapping == nullptr || is_active(mapping))
		{
			return;
		}

		m_mappings.push_back(mapping);
	}

	void ActiveInputMappings::remove(InputMapping* mapping)
	{
		auto it = rsl::find(m_mappings.begin(), m_mappings.end(), mapping);
		if (it == m_mappings.end())
		{
			return;
		}

		// Erasing while input is handled would shift the mappings that still need to receive it
		if (m_is_dispatching)
		{
			*it = nullptr;
		}
		else
		{
			m_mappings.erase(it);
		}
	}

	bool ActiveInputMappings::is_active(const InputMapping* mapping) const
	{
		return mapping != nullptr && rsl::find(m_mappings.cbegin(), m_mappings.cend(), mapping) != m_mappings.cend();
	}

	void ActiveInputMappings::on_key_down(const KeyDown& ev)
	{
		KeyState key_state{};
		key_state.action.device = InputDeviceType::Keyboard;
		key_state.action.data.key_code = ev.key();
		key_state.ticks_pressed = ev.num_ticks();

		m_is_dispatching = true;

		// Get the count before dispatching, as we can dispatch twice (pressed and down)
		// A mapping added by a pressed callback shouldn't receive the down of the same event
		const s32 num_mappings = static_cast<s32>(m_mappings.size());

		// The first frame of a press triggers both pressed and down
		if (ev.num_ticks() == 0)
		{
			key_state.action.type = InputActionType::Pressed;
			dispatch(key_state, num_mappings);
		}

		key_state.action.type = InputActionType::Down;
		dispatch(key_state, num_mappings);

		m_is_dispatching = false;
		remove_inactive_mappings();
	}

	void ActiveInputMappings::on_key_up(const KeyUp& ev)
	{
		// Mappings added by a callback don't receive this input
		const s32 num_mappings = static_cast<s32>(m_mappings.size());

		KeyState key_state{};
		key_state.action.device = InputDeviceType::Keyboard;
		key_state.action.type = InputActionType::Up;
		key_state.action.data.key_code = ev.key();
		key_state.ticks_pressed = -1;

		m_is_dispatching = true;
		dispatch(key_state, num_mappings);
		m_is_dispatching = false;

		remove_inactive_mappings();
	}

	void ActiveInputMappings::dispatch(const KeyState& keyState, s32 numMappings)
	{
		// Don't use iterators or a range-based for loop here
		// handle_input calls user callbacks, which can add new mappings to m_mappings
		// This can reallocate the vector, which would invalidate the iterators we're looping with
		// An index stays valid, as new mappings are always added at the end
		for (s32 idx = 0; idx < numMappings; ++idx)
		{
			InputMapping* mapping = m_mappings[idx];
			if (mapping != nullptr)
			{
				mapping->handle_input(keyState);
			}
		}
	}

	void ActiveInputMappings::remove_inactive_mappings()
	{
		m_mappings.erase(rsl::remove(m_mappings.begin(), m_mappings.end(), nullptr), m_mappings.end());
	}

	namespace active_input_mappings
	{
		globals::GlobalUniquePtr<ActiveInputMappings> g_active_input_mappings;
		void init(globals::GlobalUniquePtr<ActiveInputMappings> activeInputMappings)
		{
			g_active_input_mappings = rsl::move(activeInputMappings);
		}
		ActiveInputMappings* instance()
		{
			return g_active_input_mappings.get();
		}
		void shutdown()
		{
			g_active_input_mappings.reset();
		}
	}
}

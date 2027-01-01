#include "rex_engine/input/active_input_mappings.h"

#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/diagnostics/log.h"
#include "rex_engine/input/key_state.h"

#include "rex_engine/event_system/events/input/key_down.h"
#include "rex_engine/event_system/events/input/key_up.h"

#include "rex_std/algorithm.h"

namespace rex
{
	DEFINE_LOG_CATEGORY(LogActiveInputMappings);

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

	void ActiveInputMappings::add(rsl::string_view name, InputMapping* mapping)
	{
		if (mapping == nullptr)
		{
			return;
		}

		const StringID name_id = StringID::create(name);
		for (const ActiveMapping& active_mapping : m_mappings)
		{
			// Removed while input is being handled, so its name can be used again
			if (active_mapping.mapping == nullptr)
			{
				continue;
			}

			const bool has_same_name = active_mapping.name == name_id;
			const bool has_same_mapping = active_mapping.mapping == mapping;
			if (has_same_name && has_same_mapping)
			{
				return;
			}
			if (has_same_name)
			{
				REX_ERROR(LogActiveInputMappings, "Cannot add input mapping '{}', another mapping is already active under that name", name);
				return;
			}
			if (has_same_mapping)
			{
				REX_ERROR(LogActiveInputMappings, "Cannot add input mapping '{}', it's already active under the name '{}'", name, active_mapping.name);
				return;
			}
		}

		m_mappings.push_back(ActiveMapping{ name_id, mapping, {} });
		mapping->reset_action_states();
	}

	void ActiveInputMappings::remove(rsl::string_view name)
	{
		const StringID name_id = StringID::create(name);
		for (s32 idx = 0; idx < static_cast<s32>(m_mappings.size()); ++idx)
		{
			// The name can also be found on a mapping that's already removed while input is being handled
			if (m_mappings[idx].mapping != nullptr && m_mappings[idx].name == name_id)
			{
				remove_at(idx);
				return;
			}
		}
	}

	void ActiveInputMappings::remove(const InputMapping* mapping)
	{
		if (mapping == nullptr)
		{
			return;
		}

		for (s32 idx = 0; idx < static_cast<s32>(m_mappings.size()); ++idx)
		{
			if (m_mappings[idx].mapping == mapping)
			{
				remove_at(idx);
				return;
			}
		}
	}

	bool ActiveInputMappings::is_active(const InputMapping* mapping) const
	{
		if (mapping == nullptr)
		{
			return false;
		}

		auto it = rsl::find_if(m_mappings.cbegin(), m_mappings.cend(), [mapping](const ActiveMapping& activeMapping) { return activeMapping.mapping == mapping; });
		return it != m_mappings.cend();
	}

	void ActiveInputMappings::on_key_down(const KeyDown& ev)
	{
		m_is_dispatching = true;
		if (ev.num_ticks() == 0)
		{
			press_key(ev.key());
		}
		else
		{
			hold_key(ev.key(), ev.num_ticks());
		}
		m_is_dispatching = false;

		remove_inactive_mappings();
	}

	void ActiveInputMappings::on_key_up(const KeyUp& ev)
	{
		m_is_dispatching = true;
		release_key(ev.key());
		m_is_dispatching = false;

		remove_inactive_mappings();
	}

	// Don't use iterators or a range-based for loop in the functions below
	// Sending input calls user callbacks, which can add new mappings to m_mappings
	// This can reallocate the vector, which would invalidate the iterators we're looping with
	// An index stays valid, as new mappings are always added at the end.
	// We loop from the end to the start, so those new mappings don't receive the input that's being handled

	void ActiveInputMappings::press_key(KeyCode key)
	{
		for (s32 idx = static_cast<s32>(m_mappings.size()) - 1; idx >= 0; --idx)
		{
			if (m_mappings[idx].mapping == nullptr)
			{
				continue;
			}

			m_mappings[idx].held_keys.push_back(key);

			// The first frame of a press triggers both pressed and down.
			// Send both before going to the next mapping. If this one gets removed by a pressed callback,
			// it still has to swallow the down
			const bool is_swallowed = send_input(idx, key, InputActionType::Pressed, 0);
			send_input(idx, key, InputActionType::Down, 0);

			if (is_swallowed)
			{
				return;
			}
		}
	}

	void ActiveInputMappings::hold_key(KeyCode key, s32 numTicks)
	{
		InputAction input{};
		input.device = InputDeviceType::Keyboard;
		input.type = InputActionType::Down;
		input.data.key_code = key;

		// A press goes from top to bottom until it's swallowed.
		// So if a mapping uses the key but didn't receive the press, while one below it did, it got added after the press
		bool is_taken_over = false;
		for (s32 idx = static_cast<s32>(m_mappings.size()) - 1; idx >= 0; --idx)
		{
			if (m_mappings[idx].mapping == nullptr)
			{
				continue;
			}

			const rsl::vector<KeyCode>& held_keys = m_mappings[idx].held_keys;
			bool mapping_has_not_received_press_event = rsl::find(held_keys.cbegin(), held_keys.cend(), key) == held_keys.cend();
			if (mapping_has_not_received_press_event)
			{
				is_taken_over |= m_mappings[idx].mapping->uses_input(input);
			}
			else if (is_taken_over)
			{
				stop_holding(idx, key);
				send_input(idx, key, InputActionType::Up, -1);
			}
			else
			{
				send_input(idx, key, InputActionType::Down, numTicks);
			}
		}
	}

	void ActiveInputMappings::release_key(KeyCode key)
	{
		for (s32 idx = static_cast<s32>(m_mappings.size()) - 1; idx >= 0; --idx)
		{
			if (stop_holding(idx, key))
			{
				send_input(idx, key, InputActionType::Up, -1);
			}
		}
	}

	bool ActiveInputMappings::send_input(s32 idx, KeyCode key, InputActionType type, s32 ticksPressed)
	{
		InputMapping* mapping = m_mappings[idx].mapping;
		if (mapping == nullptr)
		{
			return false;
		}

		KeyState key_state{};
		key_state.action.device = InputDeviceType::Keyboard;
		key_state.action.type = type;
		key_state.action.data.key_code = key;
		key_state.ticks_pressed = ticksPressed;

		return mapping->handle_input(key_state);
	}

	bool ActiveInputMappings::stop_holding(s32 idx, KeyCode key)
	{
		rsl::vector<KeyCode>& held_keys = m_mappings[idx].held_keys;
		auto it = rsl::find(held_keys.begin(), held_keys.end(), key);
		if (it == held_keys.end())
		{
			return false;
		}

		held_keys.erase(it);
		return true;
	}

	void ActiveInputMappings::remove_at(s32 idx)
	{
		// Erasing while input is handled would shift the mappings that still need to receive it
		if (m_is_dispatching)
		{
			m_mappings[idx].mapping = nullptr;
		}
		else
		{
			m_mappings.erase(m_mappings.begin() + idx);
		}
	}

	void ActiveInputMappings::remove_inactive_mappings()
	{
		m_mappings.erase(
			rsl::remove_if(m_mappings.begin(), m_mappings.end(), [](const ActiveMapping& activeMapping) { return activeMapping.mapping == nullptr; }),
			m_mappings.end());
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

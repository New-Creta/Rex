#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/engine/asset_db.h"

#include "rex_engine/diagnostics/log.h"

#include "rex_std/algorithm.h"
#include "rex_std/utility.h"

namespace rex
{
	DEFINE_LOG_CATEGORY(LogInputMapping);

	namespace
	{
		// Binding ids start at 0, a handle with this id isn't bound to anything
		constexpr s32 g_invalid_binding_id = -1;
	}

	//-------------------------------------------------------------------------
	bool ActionInputs::is_triggered_by(const InputAction& input) const
	{
		// Gamepad input can never match a pc input and vice versa, so only check the ones of the same device
		if (input.device == InputDeviceType::Gamepad)
		{
			return gamepad_input.has_value() && gamepad_input.value() == input;
		}

		for (const rsl::optional<InputAction>& pc_input : pc_inputs)
		{
			if (pc_input.has_value() && pc_input.value() == input)
			{
				return true;
			}
		}

		return false;
	}

	//-------------------------------------------------------------------------
	InputBindingHandle::InputBindingHandle()
		: m_mapping(nullptr)
		, m_binding_id(g_invalid_binding_id)
	{}
	InputBindingHandle::InputBindingHandle(InputMapping* mapping, s32 bindingId)
		: m_mapping(mapping)
		, m_binding_id(bindingId)
	{}
	InputBindingHandle::InputBindingHandle(InputBindingHandle&& other)
		: m_mapping(rsl::exchange(other.m_mapping, nullptr))
		, m_binding_id(rsl::exchange(other.m_binding_id, g_invalid_binding_id))
	{}
	InputBindingHandle::~InputBindingHandle()
	{
		reset();
	}

	InputBindingHandle& InputBindingHandle::operator=(InputBindingHandle&& other)
	{
		if (this != &other)
		{
			reset();
			m_mapping = rsl::exchange(other.m_mapping, nullptr);
			m_binding_id = rsl::exchange(other.m_binding_id, g_invalid_binding_id);
		}

		return *this;
	}

	void InputBindingHandle::reset()
	{
		if (is_bound())
		{
			m_mapping->unbind(m_binding_id);
		}

		m_mapping = nullptr;
		m_binding_id = g_invalid_binding_id;
	}
	bool InputBindingHandle::is_bound() const
	{
		return m_mapping != nullptr && m_binding_id != g_invalid_binding_id;
	}

	//-------------------------------------------------------------------------
	InputMapping::InputMapping(rsl::unordered_map<rsl::string, ActionInputs>&& mappings)
		: m_name_to_idx()
		, m_action_inputs()
		, m_bindings()
		, m_pending_bindings()
		, m_next_binding_id(0)
		, m_is_dispatching(false)
	{
		for (const auto& [name, inputs] : mappings)
		{
			auto res = m_name_to_idx.emplace(DebugStringID::create(name), static_cast<s32>(m_action_inputs.size()));
			if (!res.emplace_successful)
			{
				// The names are unique, so this can only happen if 2 of them have the same hash
				REX_ERROR(LogInputMapping, "Action '{}' has the same hash as another action of its input mapping, it's ignored. Rename one of them", name);
				continue;
			}

			m_action_inputs.push_back(inputs);
		}
	}

	void InputMapping::handle_input(const rex::KeyState& keyState)
	{
		m_is_dispatching = true;

		for (const Binding& binding : m_bindings)
		{
			// Bindings unbound while handling input have their id set to invalid
			// and get removed afterwards, so the bindings don't move around while their callbacks are called
			if (binding.id == g_invalid_binding_id)
			{
				continue;
			}

			if (m_action_inputs[binding.action_idx].is_triggered_by(keyState.action))
			{
				binding.callback(keyState);
			}
		}

		m_is_dispatching = false;
		apply_pending_changes();
	}

	InputBindingHandle InputMapping::bind_action(rsl::string_view name, input_action_callback&& callback)
	{
		auto it = m_name_to_idx.find(DebugStringID::create(name));
		if (it == m_name_to_idx.cend())
		{
			REX_ERROR(LogInputMapping, "'{}' is not a known mapping for '{}'", name, asset_db::instance()->asset_path(this));
			return InputBindingHandle();
		}

		const s32 binding_id = m_next_binding_id++;
		Binding binding{ binding_id, it->value, rsl::move(callback) };

		// Adding to the bindings while their callbacks are called could reallocate them
		if (m_is_dispatching)
		{
			m_pending_bindings.push_back(rsl::move(binding));
		}
		else
		{
			m_bindings.push_back(rsl::move(binding));
		}

		return InputBindingHandle(this, binding_id);
	}

	void InputMapping::unbind(s32 bindingId)
	{
		auto matches_id = [bindingId](const Binding& binding) { return binding.id == bindingId; };

		auto pending_it = rsl::find_if(m_pending_bindings.begin(), m_pending_bindings.end(), matches_id);
		if (pending_it != m_pending_bindings.end())
		{
			// Pending bindings aren't called yet, so they can be removed right away
			m_pending_bindings.erase(pending_it);
			return;
		}

		auto it = rsl::find_if(m_bindings.begin(), m_bindings.end(), matches_id);
		if (it == m_bindings.end())
		{
			return;
		}

		if (m_is_dispatching)
		{
			// We got here from a callback, which means handle_input is still looping over the bindings.
			// Erasing would move all bindings after this one, making the loop skip a binding and run past the end.
			// It'd also destroy the callback, which could be the one that's currently running if it unbinds itself.
			// Resetting the id makes sure it's not called anymore, apply_pending_changes erases it after the loop
			it->id = g_invalid_binding_id;
		}
		else
		{
			m_bindings.erase(it);
		}
	}

	void InputMapping::apply_pending_changes()
	{
		m_bindings.erase(
			rsl::remove_if(m_bindings.begin(), m_bindings.end(), [](const Binding& binding) { return binding.id == g_invalid_binding_id; }),
			m_bindings.end());

		for (Binding& binding : m_pending_bindings)
		{
			m_bindings.push_back(rsl::move(binding));
		}
		m_pending_bindings.clear();
	}
}

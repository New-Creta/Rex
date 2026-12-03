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
		// Binding ids start at 1, so a handle with id 0 isn't bound to anything
		constexpr s32 g_invalid_binding_id = 0;
	}

	//-------------------------------------------------------------------------
	bool ActionInputs::contains(const InputAction& input) const
	{
		for (const rsl::optional<InputAction>& pc_input : pc_inputs)
		{
			if (pc_input.has_value() && pc_input.value() == input)
			{
				return true;
			}
		}

		return gamepad_input.has_value() && gamepad_input.value() == input;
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
		, m_next_binding_id(g_invalid_binding_id + 1)
		, m_is_dispatching(false)
	{
		for (const auto& [name, inputs] : mappings)
		{
			m_name_to_idx.emplace(name, static_cast<s32>(m_action_inputs.size()));
			m_action_inputs.push_back(inputs);
		}
	}

	void InputMapping::handle_input(const rex::KeyState& keyState)
	{
		m_is_dispatching = true;

		// Bindings unbound while handling input have their id set to invalid
		// and get removed afterwards, so the bindings don't move around while their callbacks are called
		for (const Binding& binding : m_bindings)
		{
			if (binding.id != g_invalid_binding_id && m_action_inputs[binding.action_idx].contains(keyState.action))
			{
				binding.callback(keyState);
			}
		}

		m_is_dispatching = false;
		apply_pending_changes();
	}

	InputBindingHandle InputMapping::bind_action(rsl::string_view name, input_action_callback&& callback)
	{
		auto it = m_name_to_idx.find(name);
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

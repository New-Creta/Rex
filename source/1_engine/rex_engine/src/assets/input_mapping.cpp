#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/engine/asset_db.h"
#include "rex_engine/engine/engine.h"

#include "rex_engine/diagnostics/log.h"
#include "rex_engine/input/active_input_mappings.h"

#include "rex_std/algorithm.h"
#include "rex_std/utility.h"

namespace rex
{
	DEFINE_LOG_CATEGORY(LogInputMapping);

	namespace
	{
		// Binding ids start at 0, a handle with this id isn't bound to anything
		constexpr s32 g_invalid_binding_id = -1;
		constexpr s32 g_invalid_action_idx = -1;

		// Returns if both actions use the same key or button, regardless of what triggers them
		bool is_same_input(const InputAction& lhs, const InputAction& rhs)
		{
			return lhs.device == rhs.device && lhs.data.key_code == rhs.data.key_code;
		}
	}

	//-------------------------------------------------------------------------
	s32 InputCombo::find(const InputAction& input) const
	{
		for (s32 idx = 0; idx < num_inputs; ++idx)
		{
			if (is_same_input(inputs[idx], input))
			{
				return idx;
			}
		}

		return -1;
	}
	bool InputCombo::is_same_as(const InputCombo& other) const
	{
		if (type != other.type || is_order_dependent != other.is_order_dependent || num_inputs != other.num_inputs)
		{
			return false;
		}

		for (s32 idx = 0; idx < num_inputs; ++idx)
		{
			const s32 other_idx = other.find(inputs[idx]);
			if (other_idx == -1 || (is_order_dependent && other_idx != idx))
			{
				return false;
			}
		}

		return true;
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
	InputMapping::InputMapping(rsl::unordered_map<StringID, ActionInputs>&& mappings)
		: m_name_to_idx()
		, m_actions()
		, m_bindings()
		, m_pending_bindings()
		, m_next_binding_id(0)
		, m_is_dispatching(false)
	{
		for (const auto& [name, inputs] : mappings)
		{
			m_name_to_idx.emplace(name, static_cast<s32>(m_actions.size()));
			m_actions.push_back(Action{ inputs, ActionState{} });
		}
	}

	bool InputMapping::handle_input(const rex::KeyState& keyState)
	{
		// Update the states first, so callbacks that query them see the input that's being handled
		update_action_states(keyState);

		// Check this before calling the callbacks, as those can reset the states by activating the mapping again
		const bool is_used = uses_input(keyState.action);

		dispatch(keyState);

		apply_pending_changes();

		return is_used;
	}

	InputBindingHandle InputMapping::bind_action(const StringID& name, input_action_callback&& callback)
	{
		const s32 action_idx = find_action_idx(name);
		if (action_idx == g_invalid_action_idx)
		{
			return InputBindingHandle();
		}

		const s32 binding_id = m_next_binding_id++;
		Binding binding{ binding_id, action_idx, rsl::move(callback) };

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

	bool InputMapping::query_is_active() const
	{
		return active_input_mappings::instance()->is_active(this);
	}

	bool InputMapping::is_down(const StringID& name) const
	{
		const Action* action = find_queryable_action(name);
		return action != nullptr && action->is_down();
	}
	bool InputMapping::is_pressed(const StringID& name) const
	{
		return is_pressed(name, engine::instance()->frame_info().index() - 1);
	}
	bool InputMapping::is_pressed(const StringID& name, card32 afterEngineFrame) const
	{
		const Action* action = find_queryable_action(name);
		return action != nullptr && action->state.last_pressed_frame > afterEngineFrame;
	}
	bool InputMapping::is_released(const StringID& name) const
	{
		return is_released(name, engine::instance()->frame_info().index() - 1);
	}
	bool InputMapping::is_released(const StringID& name, card32 afterEngineFrame) const
	{
		const Action* action = find_queryable_action(name);
		return action != nullptr && action->state.last_released_frame > afterEngineFrame;
	}

	bool InputMapping::Action::is_down() const
	{
		for (const bool is_pc_input_down : state.is_pc_input_down)
		{
			if (is_pc_input_down)
			{
				return true;
			}
		}

		if (state.is_gamepad_input_down)
		{
			return true;
		}

		for (s32 idx = 0; idx < inputs.combos.size(); ++idx)
		{
			const rsl::optional<InputCombo>& combo = inputs.combos[idx];
			if (combo.has_value() && state.combos[idx].num_inputs_down == combo.value().num_inputs)
			{
				return true;
			}
		}

		return false;
	}

	void InputMapping::reset_action_states()
	{
		for (Action& action : m_actions)
		{
			action.state = ActionState{};
		}
	}
	bool InputMapping::uses_input(const InputAction& input) const
	{
		for (const Action& action : m_actions)
		{
			for (const rsl::optional<InputAction>& pc_input : action.inputs.pc_inputs)
			{
				if (pc_input.has_value() && is_same_input(pc_input.value(), input))
				{
					return true;
				}
			}

			if (action.inputs.gamepad_input.has_value() && is_same_input(action.inputs.gamepad_input.value(), input))
			{
				return true;
			}

			for (s32 idx = 0; idx < action.state.combos.size(); ++idx)
			{
				const rsl::optional<InputCombo>& combo = action.inputs.combos[idx];
				if (combo.has_value() && 
					action.state.combos[idx].num_inputs_down == combo.value().num_inputs && // Are the keys that are currently down the keys needed for the combo
					combo.value().find(input) != -1) // is the input part of the input to trigger the combo?
				{
					return true;
				}
			}
		}

		return false;
	}
	void InputMapping::dispatch(const KeyState& keyState)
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

			if (m_actions[binding.action_idx].state.is_triggered)
			{
				binding.callback(keyState);
			}
		}

		m_is_dispatching = false;
	}

	void InputMapping::update_action_states(const KeyState& keyState)
	{
		const card32 current_frame = engine::instance()->frame_info().index();
		const InputAction& input = keyState.action;

		for (Action& action : m_actions)
		{
			ActionState& state = action.state;

			const bool was_down = action.is_down();

			// A single input is enough to trigger the action, the combos only decide it if there's none.
			// They still have to be updated either way, otherwise they'd miss that one of their inputs got pressed or released
			const bool is_triggered_by_single_input = update_single_inputs(action, input);
			const bool is_triggered_by_combo = update_combos(action, input);
			state.is_triggered = is_triggered_by_single_input || is_triggered_by_combo;

			const bool is_down = action.is_down();

			if (!was_down && is_down)
			{
				state.last_pressed_frame = current_frame;
			}
			else if (was_down && !is_down)
			{
				state.last_released_frame = current_frame;
			}
		}
	}

	bool InputMapping::update_single_inputs(Action& action, const InputAction& input)
	{
		const ActionInputs& inputs = action.inputs;
		ActionState& state = action.state;
		const bool is_input_down = input.type != InputActionType::Up;
		bool is_triggered = false;

		// Every type changes if an input is down, but only the type it's mapped to triggers the action
		for (s32 idx = 0; idx < inputs.pc_inputs.size(); ++idx)
		{
			if (inputs.pc_inputs[idx].has_value() && is_same_input(inputs.pc_inputs[idx].value(), input))
			{
				state.is_pc_input_down[idx] = is_input_down;
				is_triggered |= inputs.pc_inputs[idx].value().type == input.type;
			}
		}
		if (inputs.gamepad_input.has_value() && is_same_input(inputs.gamepad_input.value(), input))
		{
			state.is_gamepad_input_down = is_input_down;
			is_triggered |= inputs.gamepad_input.value().type == input.type;
		}

		return is_triggered;
	}

	bool InputMapping::update_combos(Action& action, const InputAction& input)
	{
		const ActionInputs& inputs = action.inputs;
		bool is_triggered = false;

		for (s32 idx = 0; idx < inputs.combos.size(); ++idx)
		{
			if (!inputs.combos[idx].has_value())
			{
				continue;
			}

			const InputCombo& combo = inputs.combos[idx].value();
			ActionState::ComboState& combo_state = action.state.combos[idx];

			const bool was_combo_down = combo_state.num_inputs_down == combo.num_inputs;
			update_combo_state(combo, combo_state, input);
			const bool is_combo_down = combo_state.num_inputs_down == combo.num_inputs;

			if (combo.type != input.type)
			{
				continue;
			}

			switch (combo.type)
			{
			case InputActionType::Pressed: is_triggered |= !was_combo_down && is_combo_down; break;
			// Every held key sends its own input every engine frame.
			// Only look at a single one, otherwise a combo of 3 keys would trigger 3 times per frame
			case InputActionType::Down:    is_triggered |= is_combo_down && is_same_input(combo.inputs[combo.num_inputs - 1], input); break;
			case InputActionType::Up:      is_triggered |= was_combo_down && !is_combo_down; break;
			}
		}

		return is_triggered;
	}

	void InputMapping::update_combo_state(const InputCombo& combo, ActionState::ComboState& state, const InputAction& input)
	{
		const bool is_input_down = input.type != InputActionType::Up;

		if (!combo.is_order_dependent)
		{
			// Any input of the combo can come next, so all of them have to be checked
			const s32 input_idx = combo.find(input);
			if (input_idx != -1 && state.is_input_down[input_idx] != is_input_down)
			{
				state.is_input_down[input_idx] = is_input_down;
				state.num_inputs_down += is_input_down ? 1 : -1;
			}

			return;
		}

		if (is_input_down)
		{
			// Only the next input can advance the combo, so there's no need to look at the others.
			// It has to be pressed at this point, already being held means it was pressed too early
			if (input.type == InputActionType::Pressed && state.num_inputs_down < combo.num_inputs && is_same_input(combo.inputs[state.num_inputs_down], input))
			{
				++state.num_inputs_down;
			}

			return;
		}

		// Releasing an input takes the combo back to that input, everything after it has to be pressed again
		for (s32 idx = 0; idx < state.num_inputs_down; ++idx)
		{
			if (is_same_input(combo.inputs[idx], input))
			{
				state.num_inputs_down = idx;
				return;
			}
		}
	}

	s32 InputMapping::find_action_idx(const StringID& name) const
	{
		auto it = m_name_to_idx.find(name);
		if (it == m_name_to_idx.cend())
		{
			REX_ERROR(LogInputMapping, "'{}' is not a known mapping for '{}'", name, asset_db::instance()->asset_path(this));
			return g_invalid_action_idx;
		}

#ifdef REX_ENABLE_DEBUG_STRING
		// Compile time ids don't go through the string pool, so nothing checked yet if their hash is used by another name
		if (it->key.debug_string() != name.debug_string())
		{
			REX_ERROR(LogInputMapping, "'{}' has the same hash as '{}' in '{}'. Rename one of them", name, it->key, asset_db::instance()->asset_path(this));
			return g_invalid_action_idx;
		}
#endif

		return it->value;
	}

	const InputMapping::Action* InputMapping::find_queryable_action(const StringID& name) const
	{
		if (!query_is_active())
		{
			return nullptr;
		}

		const s32 action_idx = find_action_idx(name);
		if (action_idx == g_invalid_action_idx)
		{
			return nullptr;
		}

		return &m_actions[action_idx];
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

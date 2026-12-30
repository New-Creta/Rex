#pragma once

#include "rex_engine/assets/asset.h"
#include "rex_engine/engine/types.h"

#include "rex_engine/input/input_action.h"
#include "rex_engine/input/key_state.h"
#include "rex_engine/string/debug_string_id.h"

#include "rex_std/array.h"
#include "rex_std/functional.h"
#include "rex_std/optional.h"
#include "rex_std/string.h"
#include "rex_std/string_view.h"
#include "rex_std/unordered_map.h"
#include "rex_std/vector.h"

namespace rex
{
	class InputMapping;

	// The inputs that can trigger an action
	// An action can be triggered by at most 2 pc inputs (keyboard keys or mouse buttons) and 1 gamepad button
	struct ActionInputs
	{
		static constexpr s32 s_max_pc_inputs = 2;

		// Keyboard keys or mouse buttons
		rsl::array<rsl::optional<InputAction>, s_max_pc_inputs> pc_inputs;
		// Reserved for when gamepad input is supported, always empty for now
		rsl::optional<InputAction> gamepad_input;

		// Returns if the input triggers this action
		bool is_triggered_by(const InputAction& input) const;
	};

	// A handle to a callback bound to an input mapping
	// The callback stays bound for as long as the handle lives
	// and gets unbound when the handle is destroyed or reset
	// The handle must not outlive the input mapping it's bound to
	class InputBindingHandle
	{
	public:
		// Creates a handle that isn't bound to anything
		InputBindingHandle();
		InputBindingHandle(InputMapping* mapping, s32 bindingId);
		InputBindingHandle(const InputBindingHandle&) = delete;
		InputBindingHandle(InputBindingHandle&& other);
		~InputBindingHandle();

		InputBindingHandle& operator=(const InputBindingHandle&) = delete;
		InputBindingHandle& operator=(InputBindingHandle&& other);

		// Unbind the callback. Does nothing if it's not bound
		void reset();
		// Returns if the handle is bound to a callback
		bool is_bound() const;

	private:
		InputMapping* m_mapping;
		s32 m_binding_id;
	};

	// Input mapping is a structure holding input action names
	// and maps them to user inputs.
	// These user inputs in return are mapped on to callback functions
	// allowing users to give a name to a device + key/button (eg. keyboard, 'W' key) and
	// map this input onto a callback
	// A single input can trigger multiple actions
	// A mapping only receives input while it's added to the active input mappings
	class InputMapping : public Asset
	{
	public:
		using input_action_callback = rsl::function<void(const KeyState&)>;
		InputMapping(rsl::unordered_map<DebugStringID, ActionInputs>&& mappings);

		// Handle an input event
		// note we do not differentiate between pressed, down and up events
		// the user should specify their mappings to be triggered on one of them
		// and assign them to a binding
		// example:
		// m_on_press = input_mapping->bind_action("my_key_pressed", do_something_on_key_press());
		// m_on_release = input_mapping->bind_action("my_key_released", do_something_on_key_release());
		void handle_input(const KeyState& keyState);

		// bind a callback to an action of this input mapping
		// an action can have multiple callbacks bound to it, they get called in the order they're bound
		// the callback stays bound for as long as the returned handle lives
		// Callbacks can be bound and unbound from within a callback
		// A callback bound from within a callback doesn't receive the input that's being handled
		[[nodiscard]] InputBindingHandle bind_action(rsl::string_view name, input_action_callback&& callback);

	private:
		friend class InputBindingHandle;

		struct Binding
		{
			s32 id;
			s32 action_idx;
			input_action_callback callback;
		};

		// Called by the binding handle
		void unbind(s32 bindingId);
		// Callbacks are allowed to bind and unbind actions, including unbinding themselves.
		// When they do, handle_input is still looping over the bindings,
		// so adding to or erasing from the bindings at that point would break the loop.
		// Instead, those changes are recorded while input is handled:
		// - new bindings are stored in the pending bindings
		// - unbound bindings stay in the list, but with an invalid id
		// handle_input calls this function after its loop, to actually add and remove them
		void apply_pending_changes();

	private:
		// The index of each action name, used to index into the action inputs
		rsl::unordered_map<DebugStringID, s32> m_name_to_idx;
		// The inputs of each action
		rsl::vector<ActionInputs> m_action_inputs;
		// All bound callbacks, in the order they're bound
		rsl::vector<Binding> m_bindings;
		// Callbacks bound while input was handled. They get added after the input is handled
		rsl::vector<Binding> m_pending_bindings;
		s32 m_next_binding_id;
		// This is true when input is being handle (through handle_input). It's false otherwise
		bool m_is_dispatching;
	};
}

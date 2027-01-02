#pragma once

#include "rex_engine/assets/asset.h"
#include "rex_engine/engine/types.h"

#include "rex_engine/input/input_action.h"
#include "rex_engine/input/key_state.h"
#include "rex_engine/string/stringid.h"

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

	// Multiple inputs that have to be held at the same time to trigger an action
	struct InputCombo
	{
		static constexpr s32 s_min_inputs = 2;
		static constexpr s32 s_max_inputs = 4;

		// When the combo triggers its action. This only matters for callbacks, not for queries
		// - Pressed: once, when the combo gets completed
		// - Down: every engine frame the combo is held
		//   This can include the frame it's released, but always before Up
		// - Up: once, when the first input of the combo is released
		InputActionType type = InputActionType::Pressed;
		// If true, the inputs have to be pressed in the order they're listed, while holding the previous ones.
		// If false, they can be pressed in any order
		bool is_order_dependent = false;
		// Only the first num_inputs inputs are used, their own type is ignored
		rsl::array<InputAction, s_max_inputs> inputs {};
		s32 num_inputs = 0;

		// Returns the index of the key or button in this combo, or -1 if it's not part of it
		s32 find(const InputAction& input) const;
		// Returns if the other combo gets triggered by the exact same input
		bool is_same_as(const InputCombo& other) const;
	};

	// The inputs that can trigger an action
	// An action can be triggered by at most 2 pc inputs (keyboard keys or mouse buttons), 1 gamepad button and 2 combos
	// These are alternatives, any one of them is enough
	struct ActionInputs
	{
		static constexpr s32 s_max_pc_inputs = 2;
		static constexpr s32 s_max_combos = 2;

		// Keyboard keys or mouse buttons
		rsl::array<rsl::optional<InputAction>, s_max_pc_inputs> pc_inputs;
		// Reserved for when gamepad input is supported, always empty for now
		rsl::optional<InputAction> gamepad_input;
		// An array of keys and buttons or gamepad input.
		rsl::array<rsl::optional<InputCombo>, s_max_combos> combos;

		// Returns if the input triggers this action by itself, without a combo.
		// The type has to match as well, an action that's mapped to the press of a key isn't triggered by its release.
		//
		// This is not the same as InputMapping::uses_input, which ignores the type.
		// The same key can be mapped to an action twice with a different type, so the loader needs the type to find duplicates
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
		InputMapping(rsl::unordered_map<StringID, ActionInputs>&& mappings);

		// Handle an input event
		// note we do not differentiate between pressed, down and up events
		// the user should specify their mappings to be triggered on one of them
		// and assign them to a binding
		// example:
		// constexpr StringID g_my_key_pressed = "my_key_pressed"_sid;
		// constexpr StringID g_my_key_released = "my_key_released"_sid;
		// m_on_press = input_mapping->bind_action(g_my_key_pressed, do_something_on_key_press());
		// m_on_release = input_mapping->bind_action(g_my_key_released, do_something_on_key_release());
		//
		// Returns if this mapping uses the input, see uses_input
		bool handle_input(const KeyState& keyState);

		// bind a callback to an action of this input mapping
		// an action can have multiple callbacks bound to it, they get called in the order they're bound
		// the callback stays bound for as long as the returned handle lives
		// Callbacks can be bound and unbound from within a callback
		// A callback bound from within a callback doesn't receive the input that's being handled
		[[nodiscard]] InputBindingHandle bind_action(const StringID& name, input_action_callback&& callback);

		// Query the active input mappings to check if this mapping is one of them
		bool query_is_active() const;

		// Query the state of an action. These always return false if the mapping isn't active.
		//
		// Returns if the action is held. For a combo, that means all of its keys and buttons are held
		bool is_down(const StringID& name) const;
		// Returns if the action went down during the current engine frame.
		// Only use this in code that runs every engine frame, code that doesn't would miss input. Use the overload below for that
		// An input that was already held when the mapping became active is ignored, until it's released and pressed again
		bool is_pressed(const StringID& name) const;
		// Returns if the action went down after the given engine frame, no matter if it's still down.
		// Code that doesn't run every engine frame can pass the last engine frame it ran in, to see all input since then
		bool is_pressed(const StringID& name, card32 afterEngineFrame) const;
		// Returns if the action went up during the current engine frame.
		// Only use this in code that runs every engine frame, just like is_pressed
		bool is_released(const StringID& name) const;
		// Returns if the action went up after the given engine frame, no matter if it's down again
		bool is_released(const StringID& name, card32 afterEngineFrame) const;

	private:
		friend class InputBindingHandle;
		friend class ActiveInputMappings;

		// The state of an action, used for queries
		struct ActionState
		{
			// Engine frames start at 0, so this is before all of them
			static constexpr card32 s_never = -1;

			struct ComboState
			{
				// The number of inputs that are down.
				// For an order dependent combo, this is also the index of the input that has to be pressed next
				s32 num_inputs_down = 0;
				// Which inputs are down, has the same indices as the inputs of the combo.
				// Not used by order dependent combos, for those it's always the first num_inputs_down inputs
				rsl::array<bool, InputCombo::s_max_inputs> is_input_down {};
			};

			// Tracked per input, so releasing one doesn't release the action while another one is held.
			// These have the same indices as the pc inputs and the combos of the action
			rsl::array<bool, ActionInputs::s_max_pc_inputs> is_pc_input_down {};
			bool is_gamepad_input_down = false;
			rsl::array<ComboState, ActionInputs::s_max_combos> combos {};
			// The engine frames in which the action last went down and up.
			// We only store when it happened, it's up to the code that queries to decide how far it wants to look back
			card32 last_pressed_frame = s_never;
			card32 last_released_frame = s_never;
			// If the input that's being handled triggers the callbacks of the action
			bool is_triggered = false;
		};

		// A wrapper around an action's possible inputs
		// and the state of those inputs
		struct Action
		{
			// The inputs that trigger the action
			ActionInputs inputs;
			ActionState state;

			// Returns if any of the inputs or combos is held
			bool is_down() const;
		};

		// Called by the active input mappings when this mapping becomes active.
		// The mapping didn't receive input while it was inactive, so its old state can't be trusted
		void reset_action_states();

		// Returns if an action of this mapping uses the key or button, no matter when it's triggered or if anything is bound to it.
		// Inputs of a combo only count while the entire combo is held.
		//
		// This is not the same as ActionInputs::is_triggered_by, which only returns true if the type matches as well.
		// This decides if the mapping swallows a key, and a key has to be swallowed as a whole.
		// eg. if the menu uses the press of 'W' and the player moves while 'W' is down,
		// checking the type would only swallow the press and the player would still move.
		// It also needs to know which combos are held, which is state of the mapping that ActionInputs doesn't have
		bool uses_input(const InputAction& input) const;

		// Call the callbacks of all actions triggered by the input
		void dispatch(const KeyState& keyState);

		void update_action_states(const KeyState& keyState);
		// Update which single inputs (the ones that aren't part of a combo) of the action are down.
		// Returns if the input triggers the action by itself
		static bool update_single_inputs(Action& action, const InputAction& input);
		// Update the combos of the action. Returns if the input triggers any of them
		static bool update_combos(Action& action, const InputAction& input);
		// Update which inputs of the combo are down
		static void update_combo_state(const InputCombo& combo, ActionState::ComboState& state, const InputAction& input);
		// Returns the index of the action, or -1 if there's no action with this name
		s32 find_action_idx(const StringID& name) const;
		// Returns null if the mapping isn't active or if there's no action with this name
		const Action* find_queryable_action(const StringID& name) const;

		// A binding connects an action to a single callback.
		// An action can have zero or more bindings, one for each callback that's bound to it.
		//
		// Actions are reached from 2 sides:
		// - Developers use the name of an action, to bind callbacks to it or to query its state
		//     name -> action -> bind / query state
		// - The engine uses the key or button that comes in, to call the callbacks of every action it triggers
		//     key -> zero or more actions -> zero or more bindings each -> 1 callback each
		//
		// Queries don't need a binding, they read the state of the action directly
		struct Binding
		{
			// Identifies the binding, so its handle can unbind it. Invalid if it got unbound while input was handled
			s32 id;
			// The action that triggers the callback, an index into the actions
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
		// The index of each action name, used to index into the actions
		rsl::unordered_map<StringID, s32> m_name_to_idx;
		rsl::vector<Action> m_actions;
		// All bound callbacks, in the order they're bound
		rsl::vector<Binding> m_bindings;
		// Callbacks bound while input was handled. They get added after the input is handled
		rsl::vector<Binding> m_pending_bindings;
		s32 m_next_binding_id;
		// This is true when input is being handle (through handle_input). It's false otherwise
		bool m_is_dispatching;
	};
}

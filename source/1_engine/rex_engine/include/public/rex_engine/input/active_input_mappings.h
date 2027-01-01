#pragma once

#include "rex_engine/engine/globals.h"
#include "rex_engine/engine/types.h"
#include "rex_engine/event_system/event_system.h"
#include "rex_engine/input/input_action.h"
#include "rex_engine/input/key_code.h"
#include "rex_engine/string/stringid.h"

#include "rex_std/string_view.h"
#include "rex_std/vector.h"

namespace rex
{
	class InputMapping;
	class KeyDown;
	class KeyUp;
	struct KeyState;

	// Holds the input mappings that currently receive input
	// Only the callbacks of active mappings are called when input comes in
	// This allows users to swap key binds around depending on what the game is doing
	// eg. the menu adds its mapping when it opens and removes it again when it closes
	//
	// Mappings are stacked, the last one added is on top and receives input first.
	// If it uses the key, it swallows it and the mappings below don't receive it. Otherwise the next mapping gets it.
	// A combo only swallows the key that completes it, the keys before that are still passed on.
	// This is based on the keys in the mapping, a key gets swallowed even if nothing is bound to its action.
	// eg. if 'W' is used by both the menu and the player, only the menu receives it while it's open
	//
	// A key press belongs to the mappings that received it, until the key is released:
	// - if they get removed while the key is held, no other mapping receives the rest of that press, including its release
	// - if a mapping that uses the key gets added on top, the mappings below receive a release.
	//   The new mapping only receives the key once it's pressed again
	// eg. if the player walks with 'W' while the menu opens, the player stops and the menu doesn't react to it
	//
	// Mappings can safely be added or removed from within an input callback
	// A mapping added from within a callback doesn't receive the input that's being handled
	// that way the button press that opens a menu doesn't immediately get handled by the menu as well
	class ActiveInputMappings
	{
	public:
		ActiveInputMappings();
		ActiveInputMappings(const ActiveInputMappings&) = delete;
		ActiveInputMappings(ActiveInputMappings&&) = delete;
		~ActiveInputMappings();

		ActiveInputMappings& operator=(const ActiveInputMappings&) = delete;
		ActiveInputMappings& operator=(ActiveInputMappings&&) = delete;

		// Start sending input to the mapping. The name can be used to remove the mapping again
		// Adding a mapping that's already active under the same name does nothing
		// Every name and every mapping can only be active once, an error is logged otherwise
		void add(rsl::string_view name, InputMapping* mapping);
		// Stop sending input to the mapping. Removing a mapping that's not active does nothing
		void remove(rsl::string_view name);
		void remove(const InputMapping* mapping);
		// Returns if the mapping is currently receiving input
		bool is_active(const InputMapping* mapping) const;

	private:
		struct ActiveMapping
		{
			StringID name;
			InputMapping* mapping;
			// The keys that were pressed while this mapping was active and that it received.
			// It only receives Down and Up for these keys
			rsl::vector<KeyCode> held_keys;
		};

		void on_key_down(const KeyDown& ev);
		void on_key_up(const KeyUp& ev);

		// Send a new press to the mappings from top to bottom, until one of them swallows it
		void press_key(KeyCode key);
		// Handle a key that's still held. Only mappings that received its press are sent anything:
		// - normally they receive a Down
		// - if a mapping that uses the key got added above them after the press, they receive an Up instead and stop holding the key.
		//   The added mapping itself receives nothing, until the key is released and pressed again
		void hold_key(KeyCode key, s32 numTicks);
		// Send the release of a key to the mappings that received its press
		void release_key(KeyCode key);
		// Send the input to the mapping at the given index, does nothing if it got removed while input is being handled.
		// Returns if the mapping uses the input
		bool send_input(s32 idx, KeyCode key, InputActionType type, s32 ticksPressed);
		// Forget that the mapping holds the key. Returns false if it wasn't holding it
		bool stop_holding(s32 idx, KeyCode key);
		// Remove the mapping at the given index
		void remove_at(s32 idx);
		// Remove the mappings that got removed while input was being handled
		void remove_inactive_mappings();

	private:
		// Mappings that get removed while input is handled have their pointer set to null
		// and are removed after the input is handled
		rsl::vector<ActiveMapping> m_mappings;
		SubscriptionHandle m_key_down_subscription;
		SubscriptionHandle m_key_up_subscription;
		bool m_is_dispatching;
	};

	namespace active_input_mappings
	{
		void init(globals::GlobalUniquePtr<ActiveInputMappings> activeInputMappings);
		ActiveInputMappings* instance();
		void shutdown();
	}
}

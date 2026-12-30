#pragma once

#include "rex_engine/engine/globals.h"
#include "rex_engine/engine/types.h"
#include "rex_engine/event_system/event_system.h"
#include "rex_engine/string/debug_string_id.h"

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
			DebugStringID name;
			InputMapping* mapping;
		};

		void on_key_down(const KeyDown& ev);
		void on_key_up(const KeyUp& ev);

		// Send the input to the first numMappings mappings
		void dispatch(const KeyState& keyState, s32 numMappings);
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

#include "rex_engine/serialization/text_loaders/input_mapping_loader_json.h"

#include "rex_engine/assets/input_mapping.h"
#include "rex_engine/diagnostics/log.h"
#include "rex_engine/string/debug_string_id.h"
#include "rex_engine/text_processing/json.h"

#include "rex_engine/input/input_action.h"

#include "rex_std/algorithm.h"
#include "rex_std/optional.h"
#include "rex_std/bonus/utility/enum_reflection.h"

namespace rex
{
	namespace
	{
		// Parses an entry that's triggered by a single input, which is one of:
		//   "key": "X"          a keyboard key
		//   "button": "Left"    a mouse button
		// Logs a warning and returns an invalid optional if the entry is invalid
		rsl::optional<InputAction> parse_input_action(const rex::json::json& mapping, InputActionType type, s32 entryIdx, rsl::string_view assetPath)
		{
			InputAction action{};
			action.type = type;

			if (mapping.contains("key"))
			{
				rsl::optional<rsl::string_view> key_str = json::read_string(mapping, "key");
				rsl::optional<KeyCode> key = key_str.has_value()
					? rsl::enum_refl::enum_cast<KeyCode>(key_str.value())
					: rsl::nullopt;
				if (!key.has_value())
				{
					REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' has an invalid key, it's ignored", entryIdx, assetPath);
					return rsl::nullopt;
				}

				action.device = InputDeviceType::Keyboard;
				action.data.key_code = key.value();
			}
			else
			{
				rsl::optional<rsl::string_view> button_str = json::read_string(mapping, "button");
				rsl::optional<MouseButton> button = button_str.has_value()
					? rsl::enum_refl::enum_cast<MouseButton>(button_str.value())
					: rsl::nullopt;
				if (!button.has_value())
				{
					REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' has an invalid button, it's ignored", entryIdx, assetPath);
					return rsl::nullopt;
				}

				action.device = InputDeviceType::Mouse;
				action.data.mouse_button = button.value();
			}

			return action;
		}

		// Reads when an entry triggers its action
		// Logs a warning and returns an invalid optional if the type is invalid
		rsl::optional<InputActionType> parse_type(const rex::json::json& mapping, s32 entryIdx, rsl::string_view assetPath)
		{
			rsl::optional<rsl::string_view> type_str = json::read_string(mapping, "type");
			if (!type_str.has_value())
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' has no \"type\" string, it's ignored", entryIdx, assetPath);
				return rsl::nullopt;
			}
			rsl::optional<InputActionType> type = rsl::enum_refl::enum_cast<InputActionType>(type_str.value());
			if (!type.has_value())
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' has an invalid type '{}', it's ignored", entryIdx, assetPath, type_str.value());
			}

			return type;
		}

		// Parses an entry that's triggered by a combo of keyboard keys:
		//   "combo": [ "X", "Z" ]       the keys that have to be held at the same time
		//   "order_dependent": true     optional, if the keys have to be pressed in the order they're listed. False by default
		// Logs a warning and returns an invalid optional if the entry is invalid
		rsl::optional<InputCombo> parse_input_combo(const rex::json::json& mapping, InputActionType type, s32 entryIdx, rsl::string_view assetPath)
		{
			InputCombo combo{};
			combo.type = type;

			if (mapping.contains("order_dependent"))
			{
				const rex::json::json& order_dependent = mapping["order_dependent"];
				if (!order_dependent.is_boolean())
				{
					REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' needs \"order_dependent\" to be true or false, it's ignored", entryIdx, assetPath);
					return rsl::nullopt;
				}
				combo.is_order_dependent = order_dependent.get<bool>();
			}

			const rex::json::json& combo_keys = mapping["combo"];
			const s32 num_keys = combo_keys.is_array() ? static_cast<s32>(combo_keys.size()) : 0;
			if (num_keys < InputCombo::s_min_inputs || num_keys > InputCombo::s_max_inputs)
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' needs \"combo\" to be an array of {} to {} keys, it's ignored", entryIdx, assetPath, InputCombo::s_min_inputs, InputCombo::s_max_inputs);
				return rsl::nullopt;
			}

			for (const rex::json::json& key_json : combo_keys)
			{
				rsl::optional<KeyCode> key = key_json.is_string()
					? rsl::enum_refl::enum_cast<KeyCode>(key_json.get<rsl::string_view>())
					: rsl::nullopt;
				if (!key.has_value())
				{
					REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' has an invalid key in its combo, it's ignored", entryIdx, assetPath);
					return rsl::nullopt;
				}

				InputAction input{};
				input.device = InputDeviceType::Keyboard;
				input.type = type;
				input.data.key_code = key.value();
				if (combo.find(input) != -1)
				{
					REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' has the same key in its combo twice, it's ignored", entryIdx, assetPath);
					return rsl::nullopt;
				}

				combo.inputs[combo.num_inputs++] = input;
			}

			return combo;
		}

		// Parses the input of an entry and adds it to the outMappings of its action
		// Logs a warning and adds nothing if the entry is invalid or if the action has no room for it
		void add_entry(ActionInputs& outMappings, const rex::json::json& mapping, rsl::string_view name, s32 entryIdx, rsl::string_view assetPath)
		{
			rsl::optional<InputActionType> type = parse_type(mapping, entryIdx, assetPath);
			if (!type.has_value())
			{
				return;
			}

			if (mapping.contains("gamepad"))
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' uses a gamepad button, gamepad input is not supported yet. It's ignored", entryIdx, assetPath);
				return;
			}

			const bool has_combo = mapping.contains("combo");
			const s32 num_input_kinds = static_cast<s32>(mapping.contains("key")) + static_cast<s32>(mapping.contains("button")) + static_cast<s32>(has_combo);
			if (num_input_kinds != 1)
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' needs exactly one of \"key\", \"button\" or \"combo\", it's ignored", entryIdx, assetPath);
				return;
			}
			if (!has_combo && mapping.contains("order_dependent"))
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' has \"order_dependent\" but no \"combo\", it's ignored", entryIdx, assetPath);
				return;
			}

			if (has_combo)
			{
				rsl::optional<InputCombo> combo = parse_input_combo(mapping, type.value(), entryIdx, assetPath);
				if (!combo.has_value())
				{
					return;
				}

				for (rsl::optional<InputCombo>& slot : outMappings.combos)
				{
					if (!slot.has_value())
					{
						slot = combo.value();
						return;
					}
					if (slot.value().is_same_as(combo.value()))
					{
						REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' maps the same combo to '{}' twice, it's ignored", entryIdx, assetPath, name);
						return;
					}
				}

				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' maps more than {} combos to '{}', it's ignored", entryIdx, assetPath, ActionInputs::s_max_combos, name);
				return;
			}

			rsl::optional<InputAction> action = parse_input_action(mapping, type.value(), entryIdx, assetPath);
			if (!action.has_value())
			{
				return;
			}
			if (outMappings.is_triggered_by(action.value()))
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' maps the same input to '{}' twice, it's ignored", entryIdx, assetPath, name);
				return;
			}

			auto free_slot = rsl::find_if(outMappings.pc_inputs.begin(), outMappings.pc_inputs.end(), [](const rsl::optional<InputAction>& slot) { return !slot.has_value(); });
			if (free_slot == outMappings.pc_inputs.end())
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' maps more than {} keys or mouse buttons to '{}', it's ignored", entryIdx, assetPath, ActionInputs::s_max_pc_inputs, name);
				return;
			}

			*free_slot = action.value();
		}
	}

	InputMappingLoaderJson::InputMappingLoaderJson()
		: AssetLoader(
			{
				rsl::version(0, 0, 1),
				{ ".json" }
			})
	{

	}

	rsl::unique_ptr<Asset> InputMappingLoaderJson::load(rsl::string_view assetPath, LoadFlags loadFlags)
	{
		REX_UNUSED_PARAM(loadFlags);

		rex::json::json json_content = rex::json::read_from_file(assetPath);

		if (json_content.is_discarded())
		{
			REX_ERROR(LogAssetLoader, "Could not load InputMapping at '{}'. Json is invalid", assetPath);
			return nullptr;
		}
		if (!json_content.is_array())
		{
			REX_ERROR(LogAssetLoader, "Could not load InputMapping at '{}'. Expected an array of mappings", assetPath);
			return nullptr;
		}

		// Entries with the same name are alternatives for each other, any of them triggers the action
		rsl::unordered_map<DebugStringID, ActionInputs> mappings;
		s32 entry_idx = 0;
		for (const rex::json::json& mapping : json_content)
		{
			const s32 this_entry_idx = entry_idx++;

			if (!mapping.is_object())
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' is not an object, it's ignored", this_entry_idx, assetPath);
				continue;
			}

			rsl::optional<rsl::string_view> name = json::read_string(mapping, "name");
			if (!name.has_value() || name.value().empty())
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' has no \"name\" string, it's ignored", this_entry_idx, assetPath);
				continue;
			}

			const DebugStringID name_id = DebugStringID::create(name.value());
#ifdef REX_ENABLE_DEBUG_STRING
			// The string pool returns the string that was first stored with this hash
			// if that's a different string, the 2 names can't be told apart
			if (name_id.string() != name.value())
			{
				REX_ERROR(LogAssetLoader, "Input mapping name '{}' in '{}' has the same hash as '{}'. Rename one of them", name.value(), assetPath, name_id.string());
			}
#endif

			add_entry(mappings[name_id], mapping, name.value(), this_entry_idx, assetPath);
		}

		return rsl::make_unique<InputMapping>(rsl::move(mappings));
	}
}

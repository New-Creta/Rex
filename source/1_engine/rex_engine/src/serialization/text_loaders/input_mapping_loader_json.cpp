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
		// Parses a single mapping entry of the json file
		// Logs a warning and returns an invalid optional if the entry is invalid
		rsl::optional<InputAction> parse_input_action(const rex::json::json& mapping, s32 entryIdx, rsl::string_view assetPath)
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
				return rsl::nullopt;
			}

			InputAction action{};
			action.type = type.value();

			if (mapping.contains("gamepad"))
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' uses a gamepad button, gamepad input is not supported yet. It's ignored", entryIdx, assetPath);
				return rsl::nullopt;
			}

			const bool has_key = mapping.contains("key");
			const bool has_button = mapping.contains("button");
			if (has_key == has_button)
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' needs either a \"key\" or a \"button\", it's ignored", entryIdx, assetPath);
				return rsl::nullopt;
			}

			if (has_key)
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

		// A name can be mapped to at most 2 keyboard keys or mouse buttons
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

			rsl::optional<InputAction> action = parse_input_action(mapping, this_entry_idx, assetPath);
			if (!action.has_value())
			{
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

			ActionInputs& inputs = mappings[name_id];
			if (inputs.is_triggered_by(action.value()))
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' maps the same input to '{}' twice, it's ignored", this_entry_idx, assetPath, name.value());
				continue;
			}

			auto free_slot = rsl::find_if(inputs.pc_inputs.begin(), inputs.pc_inputs.end(), [](const rsl::optional<InputAction>& slot) { return !slot.has_value(); });
			if (free_slot == inputs.pc_inputs.end())
			{
				REX_WARN(LogAssetLoader, "Input mapping entry {} in '{}' maps more than {} keys or mouse buttons to '{}', it's ignored", this_entry_idx, assetPath, ActionInputs::s_max_pc_inputs, name.value());
				continue;
			}

			*free_slot = action.value();
		}

		return rsl::make_unique<InputMapping>(rsl::move(mappings));
	}
}

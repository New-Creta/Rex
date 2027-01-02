#pragma once

#define JSON_NOEXCEPTION
#include "rex_engine/text_processing/internal/json.hpp"

#include "rex_engine/memory/blob.h"
#include "rex_engine/memory/blob_view.h"

#include "rex_std/optional.h"
#include "rex_std/string_view.h"

namespace rex
{
	namespace json
	{
		using namespace nlohmann;

		json::json parse(memory::BlobView blob);
		json::json read_from_file(rsl::string_view filepath);

		// Returns the string stored under the key of a json object
		// Returns an invalid optional if the key doesn't exist or is not a string
		// The returned view points into the json object, so it can't outlive it
		rsl::optional<rsl::string_view> read_string(const json::json& object, rsl::string_view key);
	}
}
#include "rex_engine/text_processing/json.h"

#define JSON_NOEXCEPTION
#include "rex_engine/text_processing/internal/json.hpp"

#include "rex_engine/filesystem/vfs.h"

namespace rex
{
	namespace json
	{
		json::json parse(memory::BlobView blob)
		{
			auto start = blob.data();
			auto end = blob.data() + blob.size();
			bool allow_exceptions = false;
			bool ignore_comments = true;
			return nlohmann::json::parse(start, end, nullptr, allow_exceptions, ignore_comments);
		}

		json::json read_from_file(rsl::string_view filepath)
		{
			rex::memory::Blob file_content = rex::vfs::instance()->read_file(filepath);
			return rex::json::parse(file_content);
		}

		rsl::optional<rsl::string_view> read_string(const json::json& object, rsl::string_view key)
		{
			if (!object.contains(key) || !object[key].is_string())
			{
				return rsl::nullopt;
			}

			rsl::string_view value = object[key];
			return value;
		}
	}
}
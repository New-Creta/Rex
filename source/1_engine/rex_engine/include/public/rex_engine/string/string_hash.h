#pragma once

#include "rex_engine/engine/types.h"
#include "rex_std/bonus/functional.h"
#include "rex_std/bonus/types.h"
#include "rex_std/format.h"
#include "rex_std/internal/format/core.h"
#include "rex_std/ostream.h"
#include "rex_std/string_view.h"

namespace rex
{
	// Identifies a string by its hash, without keeping the string itself
	// This is the base of StringID, which adds the string and a way to access it
	//
	// 2 different strings with the same hash are considered equal, see StringID for more info
	class StringHash
	{
	public:
		static constexpr StringHash create_invalid()
		{
			return StringHash{};
		}
		// Only hashes the string, nothing gets added to the string pool
		static StringHash create(rsl::string_view string)
		{
			return StringHash(rsl::hash<rsl::string_view>{}(string));
		}

		// Creates an invalid hash
		constexpr StringHash()
			: m_hash(s_invalid_hash)
		{}
		constexpr explicit StringHash(rsl::hash_result hash)
			: m_hash(hash)
		{}

		// Implicit, so it can be used in a switch statement
		constexpr operator u32() const // NOLINT(google-explicit-constructor)
		{
			return value();
		}
		constexpr explicit operator bool() const
		{
			return is_valid();
		}

		constexpr bool operator<(const StringHash& rhs) const
		{
			return m_hash < rhs.m_hash;
		}
		constexpr bool operator>(const StringHash& rhs) const
		{
			return rhs.m_hash < m_hash;
		}
		constexpr bool operator==(const StringHash& other) const
		{
			return m_hash == other.m_hash;
		}
		constexpr bool operator!=(const StringHash& other) const
		{
			return !(*this == other);
		}

		constexpr bool is_valid() const
		{
			return m_hash != s_invalid_hash;
		}
		constexpr u32 value() const
		{
			return static_cast<u32>(m_hash);
		}

	private:
		static constexpr rsl::hash_result s_invalid_hash = 0;

		rsl::hash_result m_hash;
	};
}

// There's no string to print, so print the hash instead
inline rsl::ostream& operator<<(rsl::ostream& os, const rex::StringHash& stringHash)
{
	os << stringHash.value();
	return os;
}

namespace rsl
{
	inline namespace v1
	{
		template <>
		struct hash<rex::StringHash>
		{
			rsl::hash_result operator()(const rex::StringHash& stringHash) const noexcept
			{
				return stringHash.value();
			}
		};

		template <>
		struct rsl::formatter<rex::StringHash>
		{
			constexpr auto parse(format_parse_context& ctx) // NOLINT (readability-convert-member-functions-to-static)
			{
				return ctx.begin();
			}

			template <typename FormatContext>
			auto format(const rex::StringHash& stringHash, FormatContext& ctx)
			{
				return rsl::format_to(ctx.out(), "{}", stringHash.value());
			}
		};
	}
}

#pragma once

#include "rex_engine/engine/types.h"
#include "rex_std/bonus/functional.h"
#include "rex_std/bonus/types.h"
#include "rex_std/format.h"
#include "rex_std/internal/format/core.h"
#include "rex_std/ostream.h"
#include "rex_std/string_view.h"

#include <cstddef>

// The string of a StringID only exists if this is defined, release builds only keep the hash
#ifndef REX_BUILD_RELEASE
  #define REX_ENABLE_DEBUG_STRING
#endif

namespace rex
{
  // Identifies a string by its hash.
  // Use this when only the identity of the string matters (eg. as key of a map).
  // The string itself is only there to make debugging easier and doesn't exist in release builds.
  // If you need the string in release builds as well, store it separately.
  //
  // 2 different strings with the same hash are considered equal.
  // With CRC-32, which generates a 32-bit hash value, the theoretical probability of a collision occurring randomly is approximately 1 in 4.3 billion.
  // However, the likelihood can vary based on the data being hashed.
  //
  // If issues arise when using StringIDs, one possible explanation could be a hash collision.
  // You can check for this in non-release builds, by comparing the debug string with the string you expect.
  class StringID
  {
  public:
    //-------------------------------------------------------------------------
    //
    // Create an invalid StringID.
    //
    static constexpr StringID create_invalid()
    {
      return StringID{};
    }

    //-------------------------------------------------------------------------
    //
    // Create a string id at runtime.
    // If debug strings are enabled, the string gets stored in the string pool, so it doesn't need to outlive the id.
    // If the pool already has a different string with the same hash, the debug string will be that string
    //
    static StringID create(rsl::string_view string);

    //-------------------------------------------------------------------------
    //
    // Create an invalid StringID.
    //
    constexpr StringID()
      : StringID(s_invalid_hash, "Invalid StringID")
    {
    }

    //-------------------------------------------------------------------------
    //
    // Create a StringID from a hash and the string it belongs to, which has to outlive the id.
    // Users are not expected to call this directly,
    // instead use the static "create" function or the _sid literal
    //
    constexpr StringID(rsl::hash_result hash, [[maybe_unused]] rsl::string_view string)
      : m_hash(hash)
#ifdef REX_ENABLE_DEBUG_STRING
      , m_debug_string(string)
#endif
    {
    }

    //-------------------------------------------------------------------------
    // Implicit, so it can be used in a switch statement
    constexpr operator u32() const // NOLINT(google-explicit-constructor)
    {
      return value();
    }
    //-------------------------------------------------------------------------
    constexpr explicit operator bool() const
    {
      return is_valid();
    }

    //-------------------------------------------------------------------------
    constexpr bool operator<(const StringID& rhs) const
    {
      return m_hash < rhs.m_hash;
    }
    //-------------------------------------------------------------------------
    constexpr bool operator>(const StringID& rhs) const
    {
      return rhs.m_hash < m_hash;
    }
    //-------------------------------------------------------------------------
    constexpr bool operator==(const StringID& other) const
    {
      return m_hash == other.m_hash;
    }
    //-------------------------------------------------------------------------
    constexpr bool operator!=(const StringID& other) const
    {
      return !(*this == other);
    }

    //-------------------------------------------------------------------------
    constexpr bool is_valid() const
    {
      return m_hash != s_invalid_hash;
    }
    //-------------------------------------------------------------------------
    // Return the hash of the string
    constexpr u32 value() const
    {
      return static_cast<u32>(m_hash);
    }

#ifdef REX_ENABLE_DEBUG_STRING
    //-------------------------------------------------------------------------
    // Return the string that the id represents.
    // This doesn't exist in release builds, so wrap code that calls it with 'REX_ENABLE_DEBUG_STRING' checks.
    // There's no need for that if you only want to log or format the id, that prints the hash if there's no string
    constexpr rsl::string_view debug_string() const
    {
      return m_debug_string;
    }
#endif

  private:
    static constexpr rsl::hash_result s_invalid_hash = 0;

    rsl::hash_result m_hash;
#ifdef REX_ENABLE_DEBUG_STRING
    // view to the underlying string that the string id represents
    rsl::string_view m_debug_string;
#endif
  };

} // namespace rex

// Create a compile time string id, it doesn't get stored in the string pool.
// Assign it to a constexpr variable. Otherwise the compiler is allowed to create it at runtime,
// which would keep the string in release builds
constexpr rex::StringID operator""_sid(const char* string, size_t size)
{
  rsl::string_view view(string, static_cast<u32>(size)); // NOLINT(cppcoreguidelines-narrowing-conversions)
  rsl::hash_result hash = rsl::hash<rsl::string_view>{}(view);
  return rex::StringID(hash, view);
}

// Prints the string if there is one, otherwise it prints the hash
rsl::ostream& operator<<(rsl::ostream& os, const rex::StringID& stringID);

// custom specialization of rsl::hash can be injected in namespace rsl
namespace rsl
{
  inline namespace v1
  {
    //-------------------------------------------------------------------------
    template <>
    struct hash<rex::StringID>
    {
      rsl::hash_result operator()(const rex::StringID& s) const noexcept
      {
        return s.value();
      }
    };

    //-------------------------------------------------------------------------
    template <>
    struct rsl::formatter<rex::StringID>
    {
      constexpr auto parse(format_parse_context& ctx) // NOLINT (readability-convert-member-functions-to-static)
      {
        return ctx.begin();
      }

      // Prints the string if there is one, otherwise it prints the hash
      template <typename FormatContext>
      auto format(const rex::StringID& sid, FormatContext& ctx)
      {
#ifdef REX_ENABLE_DEBUG_STRING
        return rsl::format_to(ctx.out(), "{}", sid.debug_string());
#else
        return rsl::format_to(ctx.out(), "{}", sid.value());
#endif
      }
    };
  } // namespace v1
} // namespace rsl

#include "rex_engine/string/stringid.h"

#include "rex_engine/diagnostics/log.h"
#include "rex_engine/diagnostics/logging/log_macros.h"
#include "rex_engine/string/stringpool.h"

namespace rex
{
  StringID StringID::create(rsl::string_view string)
  {
#ifdef REX_ENABLE_DEBUG_STRING
    return string_pool::instance()->find_or_store(string);
#else
    // There's no string to keep alive, so there's no need to store it
    return StringID(rsl::hash<rsl::string_view>{}(string), string);
#endif
  }
} // namespace rex

//-------------------------------------------------------------------------
rsl::ostream& operator<<(rsl::ostream& os, const rex::StringID& stringID)
{
#ifdef REX_ENABLE_DEBUG_STRING
  os << stringID.debug_string();
#else
  os << stringID.value();
#endif

  return os;
}
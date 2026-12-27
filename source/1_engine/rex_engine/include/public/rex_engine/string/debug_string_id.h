#pragma once

#include "rex_engine/string/string_hash.h"
#include "rex_engine/string/stringid.h"

namespace rex
{
	// A string id whose string only exists for debugging purposes, in release builds only the hash is left.
	// Use this when only the identity of the string matters (eg. as key of a map).
	// Use a StringID if the string itself is needed in release builds as well
	//
	// Don't call string() or length() on this without wrapping that code with 'REX_ENABLE_DEBUG_STRING' checks as they don't exist in release builds

#ifndef REX_BUILD_RELEASE
	#define REX_ENABLE_DEBUG_STRING
#endif

#ifdef REX_ENABLE_DEBUG_STRING
	using DebugStringID = StringID;
#else
	using DebugStringID = StringHash;
#endif
}

#include "rex_unit_test/rex_catch2.h"

#include "rex_engine/string/stringpool.h"
#include "rex_engine/string/stringid.h"

TEST_CASE("TEST - StringPool - Find Or Store")
{
	rsl::string_view string1 = "something";
	rsl::string_view string2 = "else";

	rex::StringPool string_pool;

	rex::StringID string_id1 = string_pool.find_or_store(string1);
	rex::StringID string_id11 = string_pool.find_or_store(string1);
	rex::StringID string_id2 = string_pool.find_or_store(string2);

	REX_CHECK(string_id1.is_valid());
#ifdef REX_ENABLE_DEBUG_STRING
	REX_CHECK(string_id1.debug_string().length() == string1.length());
	REX_CHECK(string_id1.debug_string() == string1);
#endif
	REX_CHECK(string_id1 == string_id11);

	REX_CHECK(string_id2.is_valid());
#ifdef REX_ENABLE_DEBUG_STRING
	REX_CHECK(string_id2.debug_string().length() == string2.length());
	REX_CHECK(string_id2.debug_string() == string2);
#endif
}
#pragma once

#include "rex_engine/diagnostics/assert.h"
#include "rex_std/bonus/types.h"
#include "rex_engine/engine/types.h"

namespace rex
{
  constexpr void* jump_forward(void* mem, count_t count)
  {
    rsl::byte* mem_as_bytes = static_cast<rsl::byte*>(mem);
    mem_as_bytes += count;
    return mem_as_bytes;
  }
  constexpr void* jump_backward(void* mem, count_t count)
  {
    rsl::byte* mem_as_bytes = static_cast<rsl::byte*>(mem);
    mem_as_bytes -= count;
    return mem_as_bytes;
  }

  // Round a value or address up to the next multiple of alignment, alignment has to be a power of 2.
  // A value that's already a multiple of alignment is returned as is.
  //
  // Example: align(300, 256)
  //
  // mask = 256 - 1 = 255 = 0x00FF   (all bits below 256)
  //
  // (300 + 255) & ~255
  // 555 & ~255
  // 0x022B & ~0x00FF
  // 0x022B & 0xFF00
  // 0x0200
  // 512
  //
  // More examples:
  // align(256, 256) == 256  (already aligned, nothing changes)
  // align(257, 256) == 512
  // align(90, 4)    == 92
  // align(360, 4)   == 360

  template <typename T>
  constexpr T align(T addr, card32 alignment)
  {
    const card32 mask = alignment - 1;
    u64 addr_as_int = (u64)(addr);
    REX_ASSERT_X(alignment > 0, "Alignment must be bigger than 0"); // NOLINT(hicpp-signed-bitwise)
    REX_ASSERT_X((alignment & mask) == 0, "Alignment must be a power of 2"); // NOLINT(hicpp-signed-bitwise)
    addr_as_int = (addr_as_int + mask) & ~mask;                                            // NOLINT(hicpp-signed-bitwise)

    return (T)(addr_as_int);
  }
} // namespace rex
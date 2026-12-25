#pragma once

#include "rex_engine/engine/types.h"

namespace rex
{
  namespace gfx
  {
    // Alignment rules the GPU has for binding parts of a buffer.
    // Every graphics API backend checks with a static_assert that these match its own limits

    // A constant buffer can only be bound at a gpu address that's a multiple of 256 bytes.
    // 256 is used because that's what D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT is
    constexpr s32 g_constant_buffer_alignment = 256;

    // A byte address view reads its buffer as 4 byte elements, so its size has to be a multiple of 4.
    // This is the size of DXGI_FORMAT_R32_TYPELESS, the format of a raw view
    constexpr s32 g_byte_address_element_size = 4;

    // A byte address view has to start at a multiple of 16 bytes into its buffer.
    // 16 is used because that's what D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT is
    constexpr s32 g_byte_address_view_alignment = 16;
  }
}

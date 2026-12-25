#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/resources/buffer.h"

#include "rex_std/bonus/memory.h"

namespace rex
{
	namespace gfx
	{
		// A plain buffer on the GPU that shaders only read from.
		// Unlike the other buffers it has no view of its own and isn't tied to a single use.
		// Parts of it can be bound as constant buffers (by GPU address, see RenderPass::set)
		// and as byte address buffers (through views created with gal::create_byte_address_view).
		// This allows a render pass to keep all of its data in a single buffer.
		class GpuBuffer : public Buffer
		{
		public:
			GpuBuffer(u64 gpuAddress, rsl::memory_size size);

			// Return the gpu address of the start of the buffer
			u64 gpu_address() const;

		private:
			u64 m_gpu_address;
		};
	}
}

#include "rex_engine/gfx/resources/gpu_buffer.h"

namespace rex
{
	namespace gfx
	{
		GpuBuffer::GpuBuffer(u64 gpuAddress, rsl::memory_size size)
			: Buffer(size)
			, m_gpu_address(gpuAddress)
		{}

		// Return the gpu address of the start of the buffer
		u64 GpuBuffer::gpu_address() const
		{
			return m_gpu_address;
		}
	}
}

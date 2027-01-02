#include "rex_directx/resources/dx_gpu_buffer.h"

namespace rex
{
	namespace gfx
	{
		DxGpuBuffer::DxGpuBuffer(const wrl::ComPtr<ID3D12Resource>& resource, rsl::memory_size size)
			: GpuBuffer(resource->GetGPUVirtualAddress(), size)
			, DxResource(resource)
		{}

		void* DxGpuBuffer::api_object() const
		{
			return dx_object();
		}
	}
}

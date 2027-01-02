#pragma once

#include "rex_engine/gfx/resources/gpu_buffer.h"

#include "rex_directx/utility/dx_util.h"
#include "rex_directx/resources/dx_resource.h"

namespace rex
{
	namespace gfx
	{
		// A plain buffer that shaders read from, it has no views of its own
		class DxGpuBuffer : public GpuBuffer, public DxResource
		{
		public:
			DxGpuBuffer(const wrl::ComPtr<ID3D12Resource>& resource, rsl::memory_size size);

			void* api_object() const override;
		};
	}
}

#pragma once

#include "rex_engine/engine/types.h"
#include "rex_engine/gfx/system/shader_parameter_location.h"

namespace rex
{
	namespace gfx
	{
		class ConstantBuffer;
		class UnorderedAccessBuffer;
		class Texture2D;
		class Sampler2D;
		class ResourceView;
		class RenderContext;
		class RenderTarget;
		class StructuredBuffer;

		// The parameter that's bound to the shader
		enum class ShaderParameterType
		{
			Undefined,
			ConstantBuffer,
			Texture,
			Sampler,
			ByteAddress,
			UnorderedAccessView,
			StructuredBuffer
		};

		// A descriptor describing the parameter that's bound to the shader
		struct ShaderParameterDesc
		{
			ShaderParameterType type;
			s32 slot;
			s32 num_views;
		};

		// Base class for shader parameters, holding common data that's shared between shader parameters
		class ShaderParameter
		{
		public:
			ShaderParameter(const ShaderParameterDesc& desc);
			virtual ~ShaderParameter() = default;

			// The slot of a parameter
			s32 slot() const;
			// The type of a parameter
			ShaderParameterType type() const;

			// Update a certain resource within the shader parameter (it's possible there's only 1)
			virtual void update_view(s32 offset, const ConstantBuffer* cb) = 0;
			virtual void update_view(s32 offset, const UnorderedAccessBuffer* uab) = 0;
			virtual void update_view(s32 offset, const Texture2D* texture) = 0;
			virtual void update_view(s32 offset, const Sampler2D* sampler) = 0;
			virtual void update_view(s32 offset, const StructuredBuffer* sb) = 0;
			virtual void update_view(s32 offset, const ResourceView* view) = 0;
			// Point the shader parameter at a gpu address, eg. a constant buffer that lives somewhere inside a larger buffer
			virtual void update_address(s32 offset, u64 gpuAddress) = 0;

			// Bind the shader parameter to a render context
			virtual void bind_to(RenderContext* ctx) const = 0;

		private:
			ShaderParameterType m_type;
			s32 m_slot;
		};

		class ViewShaderParam : public ShaderParameter
		{
		public:
			ViewShaderParam(const ShaderParameterDesc& desc);

			// Update a certain resource within the shader parameter, guaranteed there's only 1
			void update_view(s32 offset, const ConstantBuffer* cb) override;
			void update_view(s32 offset, const UnorderedAccessBuffer* uab) override;
			void update_view(s32 offset, const Texture2D* texture) override;
			void update_view(s32 offset, const Sampler2D* sampler) override;
			void update_view(s32 offset, const StructuredBuffer* sb) override;
			void update_view(s32 offset, const ResourceView* view) override;
			// Point the shader parameter at a gpu address, guaranteed there's only 1
			void update_address(s32 offset, u64 gpuAddress) override;

			// Bind the shader parameter to a render context
			void bind_to(RenderContext* ctx) const override;

		private:
			// For single views, we need to pass the gpu address
			// as in DirectX we know the type of the resource as the function describes it (eg SetGraphicsRootConstantBufferView)
			// therefore they don't accept a resource view but the address of the resource instead
			u64 m_gpu_address;
		};

		class ViewTableShaderParam : public ShaderParameter
		{
		public:
			ViewTableShaderParam(const ShaderParameterDesc& desc);

			// Update a certain resource within the shader parameter (it's possible there's only 1)
			void update_view(s32 offset, const ConstantBuffer* cb) override;
			void update_view(s32 offset, const UnorderedAccessBuffer* uab) override;
			void update_view(s32 offset, const Texture2D* texture) override;
			void update_view(s32 offset, const Sampler2D* sampler) override;
			void update_view(s32 offset, const StructuredBuffer* sb) override;
			void update_view(s32 offset, const ResourceView* view);
			// View tables hold views, not addresses, so this asserts
			void update_address(s32 offset, u64 gpuAddress) override;

			// Bind the shader parameter to a render context
			void bind_to(RenderContext* ctx) const override;

		private:

		private:
			rsl::vector<const ResourceView*> m_views;
		};

	}
}
#pragma once

#include "rex_engine/engine/types.h"

#include "rex_engine/gfx/resources/vertex_buffer.h"
#include "rex_engine/gfx/resources/index_buffer.h"
#include "rex_engine/gfx/resources/input_layout.h"
#include "rex_engine/gfx/core/vertex.h"

#include "rex_std/memory.h"

namespace rex
{
	namespace gfx
	{
		class RenderContext;

		// The attributes every vertex of a quad has
		enum class QuadVertexFormat
		{
			Position,		// A 2D position in clip space
			PositionUv		// A 2D position in clip space and a uv, (0, 0) at the top left and (1, 1) at the bottom right
		};

		// A quad on the GPU covering the entire render target, made of 4 vertices and 6 indices
		class Quad
		{
		public:
			// The vertices of a quad, for each vertex format
			using VertexPos = VertexPos2D;
			using VertexPosUv = VertexPos2DTex;

			// Create the quad's vertex and index buffer and upload them with the given render context
			Quad(RenderContext* renderCtx, QuadVertexFormat format);

			// The input layout a pipeline needs to draw a quad of the given format
			static InputLayoutDesc input_layout(QuadVertexFormat format);

			// Set the quad's vertex and index buffer on the render context
			void bind_to(RenderContext* renderCtx);
			// Draw the quad, it must be bound first
			void draw(RenderContext* renderCtx) const;

			QuadVertexFormat format() const;

		private:
			rsl::unique_ptr<VertexBuffer> m_vb_gpu;
			rsl::unique_ptr<IndexBuffer> m_ib_gpu;
			QuadVertexFormat m_format;
		};
	}
}

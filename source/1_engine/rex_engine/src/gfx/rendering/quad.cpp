#include "rex_engine/gfx/rendering/quad.h"

#include "rex_engine/gfx/graphics.h"
#include "rex_engine/gfx/system/render_context.h"

#include "rex_std/array.h"

namespace rex
{
	namespace gfx
	{
		namespace
		{
			// Top left, top right, bottom left, bottom right
			constexpr rsl::array<glm::vec2, 4> g_positions = { glm::vec2(-1, 1), glm::vec2(1, 1), glm::vec2(-1, -1), glm::vec2(1, -1) };
			constexpr rsl::array<glm::vec2, 4> g_uvs = { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(0, 1), glm::vec2(1, 1) };

			// 2 clockwise triangles
			constexpr rsl::array<u16, 6> g_indices = { 0, 1, 2, 1, 3, 2 };

			template <typename Vertex>
			rsl::unique_ptr<VertexBuffer> create_vb(RenderContext* renderCtx, const rsl::array<Vertex, 4>& vertices)
			{
				rsl::unique_ptr<VertexBuffer> vb = gal::instance()->create_vertex_buffer(vertices.size(), sizeof(Vertex));
				renderCtx->update_buffer(vb.get(), vertices.data(), vertices.size() * sizeof(Vertex));
				renderCtx->transition_buffer(vb.get(), ResourceState::VertexAndConstantBuffer);
				return vb;
			}

			rsl::unique_ptr<VertexBuffer> create_vb_pos(RenderContext* renderCtx)
			{
				rsl::array<Quad::VertexPos, 4> vertices{};
				for (s32 i = 0; i < vertices.size(); ++i)
				{
					vertices[i] = Quad::VertexPos{ g_positions[i] };
				}
				return create_vb(renderCtx, vertices);
			}
			rsl::unique_ptr<VertexBuffer> create_vb_pos_uv(RenderContext* renderCtx)
			{
				rsl::array<Quad::VertexPosUv, 4> vertices{};
				for (s32 i = 0; i < vertices.size(); ++i)
				{
					vertices[i] = Quad::VertexPosUv{ g_positions[i], g_uvs[i] };
				}
				return create_vb(renderCtx, vertices);
			}
		}

		Quad::Quad(RenderContext* renderCtx, QuadVertexFormat format)
			: m_format(format)
		{
			switch (format)
			{
			case QuadVertexFormat::Position: 
				m_vb_gpu = create_vb_pos(renderCtx); 
				break;

			case QuadVertexFormat::PositionUv: 
				m_vb_gpu = create_vb_pos_uv(renderCtx); 
				break;
			}

			m_ib_gpu = gal::instance()->create_index_buffer(g_indices.size(), IndexBufferFormat::Uint16);
			renderCtx->update_buffer(m_ib_gpu.get(), g_indices.data(), g_indices.size() * sizeof(g_indices[0]));
			renderCtx->transition_buffer(m_ib_gpu.get(), ResourceState::IndexBuffer);
		}

		InputLayoutDesc Quad::input_layout(QuadVertexFormat format)
		{
			switch (format)
			{
			case QuadVertexFormat::Position:	return Quad::VertexPos::layout();
			case QuadVertexFormat::PositionUv:	return Quad::VertexPosUv::layout();
			}

			REX_ASSERT("Unknown quad vertex format");
			return {};
		}

		void Quad::bind_to(RenderContext* renderCtx)
		{
			renderCtx->set_vertex_buffer(m_vb_gpu.get(), 0);
			renderCtx->set_index_buffer(m_ib_gpu.get());
		}

		void Quad::draw(RenderContext* renderCtx) const
		{
			renderCtx->draw_indexed(m_ib_gpu->count(), 0, 0, 0);
		}

		QuadVertexFormat Quad::format() const
		{
			return m_format;
		}
	}
}

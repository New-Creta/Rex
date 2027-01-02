#include "rex_engine/gfx/primitives/quad.h"

#include "rex_engine/gfx/core/vertex.h"


#include "rex_engine/gfx/graphics.h"

#include "rex_std/array.h"

namespace rex
{
  namespace gfx
  {
    InputLayoutDesc quad_input_layout(QuadVertexFormat format)
    {
      switch (format)
      {
      case QuadVertexFormat::Position2D:       return VertexPos2D::layout();
      case QuadVertexFormat::Position2DUv:     return VertexPos2DTex::layout();
      case QuadVertexFormat::Position3DNormalUv: return VertexPosNormTex::layout();
      }

      REX_ASSERT("Unknown quad vertex format");
      return {};
    }

    namespace mesh_factory
    {
      namespace
      {
        // Bottom left, top left, top right, bottom right, for a quad of 1x1
        constexpr rsl::array<glm::vec2, 4> g_quad_corners = { glm::vec2(-0.5f, -0.5f), glm::vec2(-0.5f, 0.5f), glm::vec2(0.5f, 0.5f), glm::vec2(0.5f, -0.5f) };
        constexpr rsl::array<glm::vec2, 4> g_quad_uvs = { glm::vec2(0.0f, 1.0f), glm::vec2(0.0f, 0.0f), glm::vec2(1.0f, 0.0f), glm::vec2(1.0f, 1.0f) };

        // 2 clockwise triangles
        constexpr rsl::array<u16, 6> g_quad_indices = { 0, 1, 2, 0, 2, 3 };

        // Create the vertex buffer of a quad, createVertex returns the vertex of a corner
        template <typename Vertex, typename Func>
        rsl::unique_ptr<VertexBuffer> create_quad_vb(Func&& createVertex)
        {
          rsl::array<Vertex, 4> vertices{};
          for (s32 i = 0; i < vertices.size(); ++i)
          {
            vertices[i] = createVertex(i);
          }
          return gfx::gal::instance()->create_vertex_buffer(vertices.size(), sizeof(Vertex), vertices.data());
        }
      }

      StaticMesh create_quad(f32 w, f32 h, QuadVertexFormat format)
      {
        const glm::vec2 size(w, h);

        rsl::unique_ptr<VertexBuffer> vb;
        switch (format)
        {
        case QuadVertexFormat::Position2D:
          vb = create_quad_vb<VertexPos2D>([&](s32 i) { return VertexPos2D(g_quad_corners[i] * size); });
          break;
        case QuadVertexFormat::Position2DUv:
          vb = create_quad_vb<VertexPos2DTex>([&](s32 i) { return VertexPos2DTex(g_quad_corners[i] * size, g_quad_uvs[i]); });
          break;
        case QuadVertexFormat::Position3DNormalUv:
          vb = create_quad_vb<VertexPosNormTex>([&](s32 i) { return VertexPosNormTex(glm::vec3(g_quad_corners[i] * size, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), g_quad_uvs[i]); });
          break;
        }
        REX_ASSERT_X(vb != nullptr, "Unknown quad vertex format");

        // The indices are the same for every vertex format
        rsl::unique_ptr<IndexBuffer> ib = gfx::gal::instance()->create_index_buffer(g_quad_indices.size(), IndexBufferFormat::Uint16, g_quad_indices.data());

        return StaticMesh(rsl::move(vb), rsl::move(ib));
      }
    }
  }
}

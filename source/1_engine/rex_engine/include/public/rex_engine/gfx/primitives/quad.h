#pragma once

#include "rex_engine/gfx/primitives/mesh_factory.h"

#include "rex_engine/gfx/resources/input_layout.h"
#include "rex_engine/gfx/resources/static_mesh.h"

namespace rex
{
  namespace gfx
  {
    // The attributes every vertex of a quad has
    enum class QuadVertexFormat
    {
      Position2D,        // VertexPos2D
      Position2DUv,      // VertexPos2DTex
      Position3DNormalUv   // VertexPosNormTex
    };

    // The input layout a pipeline needs to draw a quad of the given format
    InputLayoutDesc quad_input_layout(QuadVertexFormat format);

    namespace mesh_factory
    {
      // Create a single quad in the XY plane, centered around the origin.
      // It goes from -w/2 to w/2 on x and from -h/2 to h/2 on y. Uv (0, 0) is at the top left, (1, 1) at the bottom right.
      StaticMesh create_quad(f32 w, f32 h, QuadVertexFormat format);
    } // namespace mesh_factory
  }
} // namespace rex

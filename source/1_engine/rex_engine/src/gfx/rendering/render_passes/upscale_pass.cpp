#include "rex_engine/gfx/rendering/render_passes/upscale_pass.h"

#include "rex_engine/gfx/system/resource_manager.h"
#include "rex_engine/gfx/system/shader_library.h"

#include "rex_engine/gfx/core/viewport.h"
#include "rex_engine/gfx/core/scissor_rect.h"

#include "rex_engine/filesystem/path.h"

#include "rex_std/algorithm.h"

namespace rex
{
	namespace gfx
	{
		struct UpscalePassVertex
		{
			glm::vec2 pos;
		};

		// Every constant buffer takes up 256 bytes anyway
		// so we store precalculated values as well, letting the shader multiply instead of divide
		// Layout must match the UpscaleMetaData cbuffer in upscale_pass.hlsl
		struct UpscaleMetaData
		{
			glm::vec2 dst_rect_top_left;        // in pixels of the destination
			glm::vec2 dst_rect_size;            // in pixels of the destination
			glm::vec2 src_pixels_per_dst_pixel; // src_size / dst_rect_size, so 1 / scale
		};

		UpscalePass::UpscalePass(const UpscalePassCreationInfo& creationInfo)
			: RenderPass(create_desc(creationInfo))
			, m_src_shader_resource_view(nullptr)
			, m_src_render_target_texture(creationInfo.src_render_target)
			, m_dst_render_target_texture(creationInfo.dst_render_target)
			, m_cached_dst_width(0)
			, m_cached_dst_height(0)
		{
			init(creationInfo);
		}

		void UpscalePass::render(rex::gfx::RenderContext* renderCtx)
		{
			// The back buffer render target doesn't track resizes, so query the size from the gal instead
			const s32 dst_width = gal::instance()->back_buffer_width();
			const s32 dst_height = gal::instance()->back_buffer_height();
			if (dst_width != m_cached_dst_width || dst_height != m_cached_dst_height)
			{
				update_dst_rect(renderCtx, dst_width, dst_height);
			}

			bind_to(renderCtx);

			// Cover the entire destination, the shader fills the area outside of the source with black
			// so the destination doesn't need to be cleared first
			const f32 dst_width_f = static_cast<f32>(dst_width);
			const f32 dst_height_f = static_cast<f32>(dst_height);
			renderCtx->set_viewport(Viewport(glm::vec2(0.0f, 0.0f), glm::vec2(dst_width_f, dst_height_f), 0.0f, 1.0f));
			renderCtx->set_scissor_rect(ScissorRect(0.0f, 0.0f, dst_width_f, dst_height_f));

			renderCtx->transition_buffer(m_src_render_target_texture, ResourceState::PixelShaderResource);

			renderCtx->set_vertex_buffer(m_tiles_vb_gpu.get(), 0);
			renderCtx->set_index_buffer(m_tiles_ib_gpu.get());
			renderCtx->draw_indexed(m_tiles_ib_gpu->count(), 0, 0, 0);
		}

		RenderPassDesc UpscalePass::create_desc(const UpscalePassCreationInfo& creationInfo) const
		{
			RenderPassDesc desc{};

			desc.name = "Upscale Pass";

			desc.pso_desc.output_merger.raster_state = rex::gfx::gal::instance()->common_raster_state(rex::gfx::CommonRasterState::DefaultDepth);

			// We're rendering directly to the back buffer
			desc.framebuffer_desc.emplace_back(creationInfo.dst_render_target);

			// Assign the shaders used for the tile renderer
			rex::scratch_string engine_shaders = rex::path::join(rex::engine::instance()->engine_root(), "shaders");
			desc.pso_desc.shader_pipeline.vs = rex::gfx::shader_lib::instance()->load(rex::path::join(engine_shaders, "upscale_pass.hlsl"), rex::gfx::ShaderType::Vertex);
			desc.pso_desc.shader_pipeline.ps = rex::gfx::shader_lib::instance()->load(rex::path::join(engine_shaders, "upscale_pass.hlsl"), rex::gfx::ShaderType::Pixel);

			desc.pso_desc.input_layout =
			{
				// Per vertex data
				rex::gfx::InputLayoutElementDesc{ rex::gfx::ShaderSemantic::Position, rex::gfx::ShaderArithmeticType::Float2 }
			};

			return desc;
		}

		void UpscalePass::init(const UpscalePassCreationInfo& creationInfo)
		{
			auto render_ctx = rex::gfx::gal::instance()->new_render_ctx();

			init_vb(render_ctx.get());
			init_ib(render_ctx.get());
			init_shader_params(creationInfo);
		}

		void UpscalePass::init_vb(RenderContext* renderCtx)
		{
			// Init the vertex buffer
			const s32 num_vertices_per_tile = 4;

			rsl::array<UpscalePassVertex, num_vertices_per_tile> tile_vertices{};

			tile_vertices[0] = UpscalePassVertex{ glm::vec2(-1, 1),  };
			tile_vertices[1] = UpscalePassVertex{ glm::vec2(1,	1),  };
			tile_vertices[2] = UpscalePassVertex{ glm::vec2(-1,	-1), };
			tile_vertices[3] = UpscalePassVertex{ glm::vec2(1,	-1), };

			if (!m_tiles_vb_gpu)
			{
				m_tiles_vb_gpu = rex::gfx::gal::instance()->create_vertex_buffer(num_vertices_per_tile, sizeof(UpscalePassVertex));
			}

			renderCtx->update_buffer(m_tiles_vb_gpu.get(), tile_vertices.data(), tile_vertices.size() * sizeof(UpscalePassVertex));
			renderCtx->transition_buffer(m_tiles_vb_gpu.get(), rex::gfx::ResourceState::VertexAndConstantBuffer);
		}
		void UpscalePass::init_ib(RenderContext * renderCtx)
		{
			const s32 num_indices_per_tile = 6;
			rsl::array<u16, 6> tile_ib{};

			tile_ib[0] = 0;
			tile_ib[1] = 1;
			tile_ib[2] = 2;

			tile_ib[3] = 1;
			tile_ib[4] = 3;
			tile_ib[5] = 2;

			m_tiles_ib_gpu = rex::gfx::gal::instance()->create_index_buffer(num_indices_per_tile, rex::gfx::IndexBufferFormat::Uint16);

			// create the constant buffer
			// -----------------------------------------
			renderCtx->update_buffer(m_tiles_ib_gpu.get(), tile_ib.data(), tile_ib.size() * sizeof(tile_ib[0]));
			renderCtx->transition_buffer(m_tiles_ib_gpu.get(), rex::gfx::ResourceState::IndexBuffer);
		}
		void UpscalePass::init_shader_params(const UpscalePassCreationInfo& creationInfo)
		{
			m_src_shader_resource_view = gal::instance()->create_srv(creationInfo.src_render_target);

			// No sampler is bound, the shader reads the source with Load so it's always nearest neighbour
			// See upscale_pass.hlsl for why
			set("src_texture", m_src_shader_resource_view);

			m_metadata_cb = gal::instance()->create_constant_buffer(sizeof(UpscaleMetaData), "Upscale Meta Data");
			set("UpscaleMetaData", m_metadata_cb.get());
		}

		void UpscalePass::update_dst_rect(RenderContext* renderCtx, s32 dstWidth, s32 dstHeight)
		{
			const s32 src_width = m_src_render_target_texture->width();
			const s32 src_height = m_src_render_target_texture->height();

			// Scale by the biggest whole number that still fits, so every source pixel is the same size on the destination
			// If the destination is smaller than the source, there is no whole number that fits, so scale it down to fit instead
			s32 dst_rect_width = 0;
			s32 dst_rect_height = 0;
			const s32 integer_scale = rsl::min(dstWidth / src_width, dstHeight / src_height);
			if (integer_scale >= 1)
			{
				dst_rect_width = src_width * integer_scale;
				dst_rect_height = src_height * integer_scale;
			}
			else
			{
				const f32 scale = rsl::min(static_cast<f32>(dstWidth) / src_width, static_cast<f32>(dstHeight) / src_height);
				dst_rect_width = rsl::max(1, static_cast<s32>(src_width * scale));
				dst_rect_height = rsl::max(1, static_cast<s32>(src_height * scale));
			}

			// Center the source on the destination, the top left is kept on a whole pixel so pixels don't get split
			UpscaleMetaData metadata{};
			metadata.dst_rect_top_left.x = static_cast<f32>((dstWidth - dst_rect_width) / 2);
			metadata.dst_rect_top_left.y = static_cast<f32>((dstHeight - dst_rect_height) / 2);
			metadata.dst_rect_size.x = static_cast<f32>(dst_rect_width);
			metadata.dst_rect_size.y = static_cast<f32>(dst_rect_height);
			metadata.src_pixels_per_dst_pixel.x = static_cast<f32>(src_width) / metadata.dst_rect_size.x;
			metadata.src_pixels_per_dst_pixel.y = static_cast<f32>(src_height) / metadata.dst_rect_size.y;

			renderCtx->update_buffer(m_metadata_cb.get(), &metadata, sizeof(metadata));
			renderCtx->transition_buffer(m_metadata_cb.get(), ResourceState::VertexAndConstantBuffer);

			m_cached_dst_width = dstWidth;
			m_cached_dst_height = dstHeight;
		}

	}
}
#include "rex_engine/gfx/rendering/render_passes/lcd_pass.h"

#include "rex_engine/gfx/system/resource_manager.h"
#include "rex_engine/gfx/system/shader_library.h"
#include "rex_engine/gfx/system/render_context.h"

#include "rex_engine/filesystem/path.h"

#include "glm/vec2.hpp"

namespace rex
{
	namespace gfx
	{
		namespace
		{
			struct LcdQuadVertex
			{
				glm::vec2 pos;
				glm::vec2 uv;
			};

			// Layout must match the LcdMetaData cbuffer in lcd.hlsl
			struct LcdMetaData
			{
				glm::vec2 inv_render_target_size;
			};
		}

		LcdPass::LcdPass(const LcdPassCreationInfo& creationInfo)
			: RenderPass(create_desc(creationInfo))
			, m_uploaded_frame(nullptr)
			, m_render_target(creationInfo.render_target)
		{
			REX_ASSERT_X(m_render_target != nullptr, "No render target provided for render pass");

			auto render_ctx = gal::instance()->new_render_ctx(nullptr, "Initialize LCD Pass");
			init_vb(render_ctx.get());
			init_ib(render_ctx.get());
			init_shader_params(render_ctx.get());
		}

		void LcdPass::render(RenderContext* renderCtx, const LcdFrame& frame, LcdFrameChanges& changes)
		{
			// The GPU's copy holds a different frame, so none of it can be reused
			if (&frame != m_uploaded_frame)
			{
				changes.mark_all();
				m_uploaded_frame = &frame;
			}

			// Upload only the bytes that changed, the rest of the GPU's copy is still up to date
			const u8* frame_bytes = reinterpret_cast<const u8*>(&frame);
			for (s32 i = 0; i < g_num_lcd_frame_sections; ++i)
			{
				const LcdFrameRange range = changes.changed_range(static_cast<LcdFrameSection>(i));
				if (range.size > 0)
				{
					renderCtx->update_buffer(m_lcd_gpu.get(), frame_bytes + range.offset, range.size, range.offset);
				}
			}
			changes.clear();

			renderCtx->transition_buffer(m_lcd_gpu.get(), ResourceState::PixelShaderResource);

			bind_to(renderCtx);

			renderCtx->set_vertex_buffer(m_quad_vb_gpu.get(), 0);
			renderCtx->set_index_buffer(m_quad_ib_gpu.get());
			renderCtx->draw_indexed(m_quad_ib_gpu->count(), 0, 0, 0);
		}

		RenderPassDesc LcdPass::create_desc(const LcdPassCreationInfo& creationInfo) const
		{
			RenderPassDesc desc{};
			desc.name = "LCD Pass";

			desc.pso_desc.output_merger.raster_state = gal::instance()->common_raster_state(CommonRasterState::DefaultDepth);
			desc.framebuffer_desc.emplace_back(creationInfo.render_target);

			rex::scratch_string engine_shaders = rex::path::join(rex::engine::instance()->engine_root(), "shaders");
			desc.pso_desc.shader_pipeline.vs = shader_lib::instance()->load(rex::path::join(engine_shaders, "lcd.hlsl"), ShaderType::Vertex);
			desc.pso_desc.shader_pipeline.ps = shader_lib::instance()->load(rex::path::join(engine_shaders, "lcd.hlsl"), ShaderType::Pixel);

			desc.pso_desc.input_layout =
			{
				InputLayoutElementDesc{ ShaderSemantic::Position, ShaderArithmeticType::Float2 },
				InputLayoutElementDesc{ ShaderSemantic::TexCoord, ShaderArithmeticType::Float2 },
			};

			return desc;
		}

		void LcdPass::init_vb(RenderContext* renderCtx)
		{
			rsl::array<LcdQuadVertex, 4> vertices{};
			vertices[0] = LcdQuadVertex{ glm::vec2(-1,  1), glm::vec2(0.0f, 0.0f) };
			vertices[1] = LcdQuadVertex{ glm::vec2( 1,  1), glm::vec2(1.0f, 0.0f) };
			vertices[2] = LcdQuadVertex{ glm::vec2(-1, -1), glm::vec2(0.0f, 1.0f) };
			vertices[3] = LcdQuadVertex{ glm::vec2( 1, -1), glm::vec2(1.0f, 1.0f) };

			m_quad_vb_gpu = gal::instance()->create_vertex_buffer(vertices.size(), sizeof(LcdQuadVertex));
			renderCtx->update_buffer(m_quad_vb_gpu.get(), vertices.data(), vertices.size() * sizeof(LcdQuadVertex));
			renderCtx->transition_buffer(m_quad_vb_gpu.get(), ResourceState::VertexAndConstantBuffer);
		}
		void LcdPass::init_ib(RenderContext* renderCtx)
		{
			rsl::array<u16, 6> indices = { 0, 1, 2, 1, 3, 2 };

			m_quad_ib_gpu = gal::instance()->create_index_buffer(indices.size(), IndexBufferFormat::Uint16);
			renderCtx->update_buffer(m_quad_ib_gpu.get(), indices.data(), indices.size() * sizeof(indices[0]));
			renderCtx->transition_buffer(m_quad_ib_gpu.get(), ResourceState::IndexBuffer);
		}
		void LcdPass::init_shader_params(RenderContext* renderCtx)
		{
			LcdMetaData metadata{};
			metadata.inv_render_target_size.x = 1.0f / m_render_target->width();
			metadata.inv_render_target_size.y = 1.0f / m_render_target->height();

			m_metadata_cb = gal::instance()->create_constant_buffer(sizeof(LcdMetaData), "LCD Meta Data");
			renderCtx->update_buffer(m_metadata_cb.get(), &metadata, sizeof(metadata));
			set("LcdMetaData", m_metadata_cb.get());

			m_lcd_gpu = gal::instance()->create_unordered_access_buffer(sizeof(LcdFrame));
			set("Lcd", m_lcd_gpu.get());
		}
	}
}
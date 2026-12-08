#include "rex_engine/gfx/rendering/scene_renderer_2d.h"

#include "rex_engine/gfx/system/resource_manager.h"

namespace rex
{
	namespace gfx
	{
		namespace
		{
			// The original Game Boy's 4 shades, used until the game sets its own palettes
			ScreenPalettes default_palettes()
			{
				const glm::vec4 shades[g_num_colors_per_palette] =
				{
					srgb_to_linear_color(0xFF, 0xFF, 0xFF),
					srgb_to_linear_color(0xAA, 0xAA, 0xAA),
					srgb_to_linear_color(0x55, 0x55, 0x55),
					srgb_to_linear_color(0x00, 0x00, 0x00),
				};

				ScreenPalettes palettes{};
				for (s32 i = 0; i < g_num_color_palettes * g_num_colors_per_palette; ++i)
				{
					palettes.bg[i] = shades[i % g_num_colors_per_palette];
					palettes.obj[i] = shades[i % g_num_colors_per_palette];
				}
				return palettes;
			}
		}

		SceneRenderer2D::SceneRenderer2D()
			: m_lcd_frame(nullptr)
			, m_lcd_changes(nullptr)
		{
			// Everything is drawn at the Game Boy's native resolution
			// The composite pass upscales it to the back buffer afterwards
			m_render_target = rex::gfx::gal::instance()->create_render_target(
				lcd::g_screen_width_px,
				lcd::g_screen_height_px,
				TextureFormat::Unorm4Srgb
				);
			auto render_ctx = gal::instance()->new_render_ctx(nullptr, "Initialize 2D Scene Renderer Render Target");
			render_ctx->transition_buffer(m_render_target.get(), ResourceState::RenderTarget);
			render_ctx->clear_render_target(m_render_target.get());

			// draw pass to render the static tiles that don't change
			// this is essentially just the background
			BlockRenderPassCreationInfo blockpass_creation_info{};
			blockpass_creation_info.render_target = m_render_target.get();

			m_block_render_pass = rsl::make_unique<BlockRenderPass>(blockpass_creation_info);

			// draw the animated tiles
			// the player, NPCs, flowers, ...
			// sprite movement in old games is found in movement.asm
			AnimatedSpritePassCreationInfo animatedspritepass_creation_info{};
			animatedspritepass_creation_info.render_target = m_render_target.get();
			m_animated_sprites_pass = rsl::make_unique<rex::gfx::SpritePass>(animatedspritepass_creation_info);

			// draw the water
			// water is animated by bit shifting its pixels
			//m_water_pass = rex::gfx::renderer::instance()->add_pass(rsl::make_unique<rex::gfx::BlockRenderPass>(inputs));

			// draw the UI
			//m_ui_pass = rex::gfx::renderer::instance()->add_render_pass(rsl::make_unique<UiPass>());

			// composite the final render target based on input of above
			CompositePassCreationInfo compositepass_creation_info{};
			compositepass_creation_info.dst_render_target = rex::gfx::gal::instance()->backbuffer_rendertarget();
			compositepass_creation_info.src_render_target = m_render_target.get();
			m_composite_pass = rsl::make_unique<CompositePass>(compositepass_creation_info);

			// draws a Game Boy frame directly from video memory
			LcdPassCreationInfo lcdpass_creation_info{};
			lcdpass_creation_info.render_target = m_render_target.get();
			m_lcd_pass = rsl::make_unique<LcdPass>(lcdpass_creation_info);

			// the colour palettes are shared by every pass that outputs colours
			m_palettes_cb = gal::instance()->create_constant_buffer(sizeof(ScreenPalettes), "Palettes");
			m_block_render_pass->set("Palettes", m_palettes_cb.get());
			m_animated_sprites_pass->set("Palettes", m_palettes_cb.get());
			m_lcd_pass->set("Palettes", m_palettes_cb.get());
			set_palettes(default_palettes());
		}

		void SceneRenderer2D::set_palettes(const ScreenPalettes& palettes)
		{
			auto render_ctx = gal::instance()->new_render_ctx(nullptr, "Update Palettes");
			render_ctx->update_buffer(m_palettes_cb.get(), &palettes, sizeof(palettes));
			render_ctx->transition_buffer(m_palettes_cb.get(), ResourceState::VertexAndConstantBuffer);
		}

		void SceneRenderer2D::set_lcd_frame(const LcdFrame* frame, LcdFrameChanges* changes)
		{
			REX_ASSERT_X((frame == nullptr) == (changes == nullptr), "An lcd frame needs its changes to be uploaded");

			m_lcd_frame = frame;
			m_lcd_changes = changes;
		}

		void SceneRenderer2D::new_frame()
		{
			// Nothing to implement
		}

		void SceneRenderer2D::render()
		{
			auto render_ctx = gal::instance()->new_render_ctx(nullptr, "2D Scene Render");

			// The back buffer doesn't need clearing, the composite pass writes every one of its pixels
			render_ctx->transition_buffer(m_render_target.get(), ResourceState::RenderTarget);
			render_ctx->set_render_target(m_render_target.get());
			render_ctx->clear_render_target(m_render_target.get());

			f32 render_target_width = static_cast<f32>(m_render_target->width());
			f32 render_target_height = static_cast<f32>(m_render_target->height());

			rex::gfx::Viewport viewport = { glm::vec2(0.0f, 0.0f), glm::vec2(render_target_width, render_target_height), 0.0f, 1.0f };
			render_ctx->set_viewport(viewport);

			rex::gfx::ScissorRect rect = { 0, 0, render_target_width, render_target_height };
			render_ctx->set_scissor_rect(rect);

			if (m_lcd_frame)
			{
				m_lcd_pass->render(render_ctx.get(), *m_lcd_frame, *m_lcd_changes);
			}
			else
			{
				render_tilemap(render_ctx.get());
				render_flipbook_animations(render_ctx.get());
				render_dynamic_animations(render_ctx.get());
			}

			m_composite_pass->render(render_ctx.get());
		}

		SpriteRenderProxy* SceneRenderer2D::create_sprite_proxy()
		{
			return m_animated_sprites_pass->add_sprite(rsl::make_unique<SpriteRenderProxy>());
		}

		void SceneRenderer2D::update_params(const SceneRenderParams& params)
		{
			m_params = params;

			m_block_render_pass->update_params(params);
			m_animated_sprites_pass->update_params(params);
		}

		const SceneRenderParams& SceneRenderer2D::current_params() const
		{
			return m_params;
		}

		void SceneRenderer2D::render_tilemap(RenderContext* renderCtx)
		{
			m_block_render_pass->render(renderCtx);
		}

		void SceneRenderer2D::render_flipbook_animations(RenderContext* renderCtx)
		{
			m_animated_sprites_pass->render(renderCtx);
		}

		void SceneRenderer2D::render_dynamic_animations(RenderContext* /*renderCtx*/)
		{

		}

		namespace scene_renderer
		{
			globals::GlobalUniquePtr<SceneRenderer2D> g_scene_renderer;
			void init(globals::GlobalUniquePtr<SceneRenderer2D> renderer)
			{
				g_scene_renderer = rsl::move(renderer);
			}
			SceneRenderer2D* instance()
			{
				return g_scene_renderer.get();
			}
			void shutdown()
			{
				g_scene_renderer.reset();
			}
		}
	}
}

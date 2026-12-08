#pragma once

#include "rex_std/memory.h"
#include "rex_std/vector.h"

#include "rex_engine/engine/globals.h"
#include "rex_engine/math/coords.h"

#include "rex_engine/gfx/rendering/renderer.h"

#include "rex_engine/gfx/rendering/render_passes/sprite_pass.h"
#include "rex_engine/gfx/rendering/render_passes/background_pass.h"
#include "rex_engine/gfx/rendering/render_passes/composite_pass.h"
#include "rex_engine/gfx/rendering/render_passes/lcd_pass.h"
#include "rex_engine/gfx/rendering/palettes.h"
#include "rex_engine/gfx/rendering/lcd_frame.h"

#include "rex_engine/gfx/resources/depth_stencil_buffer.h"

#include "rex_engine/gfx/rendering/camera_2d.h"
#include "rex_engine/gfx/rendering/render_params.h"

namespace rex
{
	namespace gfx
	{
		class SceneRenderer2D : public Renderer
		{
		public:
			SceneRenderer2D();

			// prepare a new frame
			void new_frame() override;

			// call into each render pass to render a single frame
			void render() override;

			// Add a new sprite to the renderer's representation of the world
			SpriteRenderProxy* create_sprite_proxy();

			// Update the scene render parameters
			void update_params(const SceneRenderParams& params);
			// Return the current parameters the renderer uses for the world
			const SceneRenderParams& current_params() const;

			// Set the colour palettes used by all passes
			void set_palettes(const ScreenPalettes& palettes);

			// Render a Game Boy frame directly from video memory, instead of the tilemap and sprite passes.
			// Only the parts of the frame marked in changes get uploaded, the renderer clears the changes once they're uploaded.
			// The frame and changes must stay alive until they're replaced or set to null
			void set_lcd_frame(const LcdFrame* frame, LcdFrameChanges* changes);

		private:
			void render_tilemap(RenderContext* renderCtx);
			void render_flipbook_animations(RenderContext* renderCtx);
			void render_dynamic_animations(RenderContext* renderCtx);

		private:
			// Render target that will hold the output of the renderer after all passes are done
			rsl::unique_ptr<RenderTarget> m_render_target;

			// Passes of this renderer
			rsl::unique_ptr<BlockRenderPass> m_block_render_pass;
			rsl::unique_ptr<SpritePass> m_animated_sprites_pass;
			rsl::unique_ptr<CompositePass> m_composite_pass;
			rsl::unique_ptr<LcdPass> m_lcd_pass;

			// The colour palettes, shared by all passes
			rsl::unique_ptr<ConstantBuffer> m_palettes_cb;

			// Parameters of this renderer, passed to passes for shader logic
			SceneRenderParams m_params;

			// When set, the frame is drawn by the lcd pass
			const LcdFrame* m_lcd_frame;
			// The parts of the lcd frame that need uploading
			LcdFrameChanges* m_lcd_changes;
		};

		namespace scene_renderer
		{
			void init(globals::GlobalUniquePtr<SceneRenderer2D> renderer);
			SceneRenderer2D* instance();
			void shutdown();
		}
	}
}


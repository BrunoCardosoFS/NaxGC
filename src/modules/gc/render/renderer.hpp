/*
NaxTV
Copyright (C) 2026 Bruno Cardoso <brunocardosofs@gmail.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

#include <graphics/graphics.h>

#include "modules/gc/core/manifest/manifest_validator.hpp"
#include "modules/gc/core/scene/scene.hpp"
#include "modules/gc/render/debug_overlay.hpp"
#include "modules/gc/render/rasterizer_svg.hpp"
#include "modules/gc/render/rasterizer_text.hpp"
#include "platform/render/texrender_pool.hpp"
#include "modules/gc/render/texture_cache.hpp"

namespace naxtv::gc {

constexpr std::size_t kDefaultMaxRerastersPerFrame = 64;

class Renderer {
public:
	using RerasterLogCallback =
		std::function<void(const SceneLayer &layer, uint32_t tex_width, uint32_t tex_height, double elapsed_ms)>;

	Renderer() = default;
	~Renderer();

	Renderer(const Renderer &) = delete;
	Renderer &operator=(const Renderer &) = delete;

	void set_reraster_log_callback(RerasterLogCallback cb) { reraster_log_cb_ = std::move(cb); }

	/**
	 * Configures the renderer for a validated template, initializing SvgRasterizer and
	 * TextRasterizer, populating `scene` rest bboxes, and resetting TextureCache.
	 * Optional `prepared_svg` avoids re-parsing the SVG on the graphics thread.
	 */
	void set_template(std::shared_ptr<const LoadedTemplate> tpl, Scene &scene,
			  std::shared_ptr<PreparedSvgData> prepared_svg = nullptr);

	/**
	 * Unloads the current template and frees all GPU textures.
	 */
	void clear();

	bool has_template() const noexcept { return active_template_ != nullptr; }

	/**
	 * Re-rasterizes any layers marked `content_dirty` (up to `max_layers_per_frame`)
	 * and uploads their updated bitmaps to `TextureCache`. Returns the number of layers updated.
	 * Must be called inside the OBS graphics context (`video_render` or `obs_enter_graphics`).
	 */
	std::size_t update_dirty_layers_in_graphics(Scene &scene, uint32_t output_width, uint32_t output_height,
						    std::size_t max_layers_per_frame = kDefaultMaxRerastersPerFrame,
						    bool measure_reraster_time = false);

	/**
	 * Draws all visible non-mask layers in SVG z-order using GPU matrices and premultiplied alpha blending.
	 * Must be called inside `video_render`.
	 */
	void render(Scene &scene, uint32_t output_width, uint32_t output_height, bool measure_reraster_time = false);

	/**
	 * Draws bounding boxes, pivots, layer IDs, and performance HUD over the rendered scene.
	 * Must be called inside `video_render`.
	 */
	void render_debug_overlay(const Scene &scene, const DebugFrameMetrics &metrics, uint32_t output_width,
				  uint32_t output_height);

	/**
	 * Releases GPU resources owned by the debug overlay. Must be called inside the graphics context.
	 */
	void release_debug_overlay_in_graphics() noexcept;

	std::size_t last_frame_reraster_count() const noexcept { return last_frame_reraster_count_; }
	std::size_t active_texture_count() const noexcept { return texture_cache_.active_texture_count(); }

private:
	bool ensure_effect_in_graphics();
	bool ensure_mask_effect_in_graphics();
	void draw_slot_with_matrix(const LayerTextureSlot &slot, const Mat2D &canvas_to_output,
				   const Mat2D &world_matrix, double opacity, bool linear_srgb);
	void draw_masked_layer(const Scene &scene, std::size_t layer_index, const Mat2D &canvas_to_output,
			       bool linear_srgb);

	std::shared_ptr<const LoadedTemplate> active_template_;
	SvgRasterizer svg_rasterizer_;
	TextRasterizer text_rasterizer_;
	TextureCache texture_cache_;
	TexrenderPool texrender_pool_;
	DebugOverlay debug_overlay_;
	RerasterLogCallback reraster_log_cb_;
	std::vector<bool> layer_has_dynamic_content_;
	std::size_t last_frame_reraster_count_{0};

	bool implicit_bg_dirty_{false};
	uint64_t last_font_registry_generation_{0};
	double last_canvas_scale_x_{1.0};
	double last_canvas_scale_y_{1.0};

	gs_effect_t *layer_effect_{nullptr};
	gs_eparam_t *image_param_{nullptr};
	gs_eparam_t *opacity_param_{nullptr};
	gs_technique_t *tech_layer_draw_{nullptr};
	gs_technique_t *tech_layer_draw_srgb_{nullptr};

	gs_effect_t *mask_effect_{nullptr};
	gs_eparam_t *mask_image_param_{nullptr};
	gs_eparam_t *mask_target_param_{nullptr};
	gs_eparam_t *mask_uv_row0_param_{nullptr};
	gs_eparam_t *mask_uv_row1_param_{nullptr};
	gs_eparam_t *mask_layer_opacity_param_{nullptr};
	gs_eparam_t *mask_opacity_param_{nullptr};
	gs_technique_t *tech_mask_alpha_{nullptr};
	gs_technique_t *tech_mask_alpha_srgb_{nullptr};
	gs_technique_t *tech_mask_inverse_{nullptr};
	gs_technique_t *tech_mask_inverse_srgb_{nullptr};
};

} // namespace naxtv::gc

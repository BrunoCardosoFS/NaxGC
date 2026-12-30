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

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <graphics/graphics.h>

#include "modules/gc/core/anim/animator.hpp"
#include "modules/gc/core/scene/scene.hpp"
#include "common/util/mat2d.hpp"

namespace naxtv::gc {

struct DebugFrameMetrics {
	double animator_fps{0.0};
	double tick_avg_ms{0.0};
	double tick_max_ms{0.0};
	double render_avg_ms{0.0};
	double render_max_ms{0.0};
	std::size_t texture_count{0};
	double rerasters_per_sec{0.0};
	uint64_t total_rerasters{0};
	uint32_t canvas_width{0};
	uint32_t canvas_height{0};
	uint32_t output_width{0};
	uint32_t output_height{0};
	std::string_view template_id;
	const std::vector<ActiveClipDebugInfo> *active_clips{nullptr};
};

class DebugOverlay {
public:
	DebugOverlay() = default;
	~DebugOverlay();

	DebugOverlay(const DebugOverlay &) = delete;
	DebugOverlay &operator=(const DebugOverlay &) = delete;

	void invalidate_template();
	void clear() noexcept;
	void clear_in_graphics() noexcept;

	void render_in_graphics(const Scene &scene, const DebugFrameMetrics &metrics, const Mat2D &canvas_to_output,
				uint32_t output_width, uint32_t output_height, gs_effect_t *layer_effect,
				gs_eparam_t *image_param, gs_eparam_t *opacity_param, gs_technique_t *draw_tech,
				bool linear_srgb);

private:
	struct DebugVertex {
		float x;
		float y;
	};

	struct LabelTextureSlot {
		gs_texture_t *texture{nullptr};
		uint32_t width{0};
		uint32_t height{0};
	};

	void rebuild_labels_in_graphics(const Scene &scene);
	void update_hud_if_due_in_graphics(const DebugFrameMetrics &metrics);
	void draw_sprite_at(gs_texture_t *tex, uint32_t w, uint32_t h, float x, float y, gs_eparam_t *image_param,
			    gs_eparam_t *opacity_param, gs_technique_t *draw_tech);

	std::vector<LabelTextureSlot> label_slots_;
	bool labels_dirty_{true};

	gs_texture_t *hud_texture_{nullptr};
	uint32_t hud_width_{0};
	uint32_t hud_height_{0};
	bool hud_dirty_{true};
	std::chrono::steady_clock::time_point last_hud_update_{};

	// Reusable vertex buffers (zero steady-state allocations)
	std::vector<DebugVertex> svg_verts_;
	std::vector<DebugVertex> hidden_verts_;
	std::vector<DebugVertex> text_verts_;
	std::vector<DebugVertex> mask_verts_;
	std::vector<DebugVertex> pivot_verts_;
};

} // namespace naxtv::gc

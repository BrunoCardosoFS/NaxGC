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

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "modules/gc/core/manifest/manifest_validator.hpp"
#include "modules/gc/core/scene/scene.hpp"
#include "common/util/color.hpp"
#include "common/util/mat2d.hpp"

namespace lunasvg {
class Document;
}

namespace naxtv::gc {

constexpr double kSvgRasterPaddingPx = 2.0;
constexpr uint32_t kMaxLayerTextureDimension = 8192;

struct RasterizedBitmap {
	std::vector<uint8_t> bgra_premultiplied;
	uint32_t width{0};
	uint32_t height{0};
	Rect2D canvas_rect{};
	double content_width{0.0};

	bool empty() const noexcept { return width == 0 || height == 0 || bgra_premultiplied.empty(); }
};

struct CachedLayerSvgDoc {
	std::unique_ptr<lunasvg::Document> doc;
	std::string isolated_svg;
	bool is_direct_shape{false};
	std::string orig_fill;
	std::string orig_stroke;
	std::string orig_stroke_width;
	bool has_applied_overrides{false};
	std::optional<Color> last_fill;
	std::optional<Color> last_stroke;
	std::optional<double> last_stroke_width;
};

struct PreparedSvgData {
	uint32_t canvas_width{1920};
	uint32_t canvas_height{1080};
	double doc_width{1920.0};
	double doc_height{1080.0};
	std::string svg_content;
	SvgInspectionResult svg_info;
	std::unordered_set<std::string> declared_layer_svg_ids;
	std::unordered_set<std::string> text_or_image_frame_svg_ids;
	std::unordered_map<std::string, Rect2D> computed_bboxes_by_svg_id;
	std::unordered_map<std::string, CachedLayerSvgDoc> cached_layer_docs;
	std::unique_ptr<lunasvg::Document> implicit_bg_doc;
	bool has_implicit_background{false};

	PreparedSvgData() = default;
	~PreparedSvgData();
	PreparedSvgData(PreparedSvgData &&) noexcept = default;
	PreparedSvgData &operator=(PreparedSvgData &&) noexcept = default;
};

class SvgRasterizer {
public:
	SvgRasterizer() = default;
	explicit SvgRasterizer(const LoadedTemplate &tpl);
	explicit SvgRasterizer(std::shared_ptr<PreparedSvgData> prepared);

	/**
	 * Performs CPU-only SVG inspection, bbox probing, and isolated DOM document pre-parsing.
	 * Safe to execute on a background worker thread.
	 */
	static std::shared_ptr<PreparedSvgData> prepare(const LoadedTemplate &tpl);

	/**
	 * Populates `rest_bbox` on every layer in `scene` using exact SVG geometry in canvas coordinates.
	 */
	void populate_scene_rest_bboxes(Scene &scene) const;

	/**
	 * Rasterizes a single `type: "svg"` layer into a tight-bbox premultiplied BGRA bitmap.
	 * Uses the pre-parsed isolated lunasvg::Document cache when available.
	 */
	RasterizedBitmap rasterize_layer(const SceneLayer &layer, double canvas_scale_x = 1.0,
					 double canvas_scale_y = 1.0) const;

	/**
	 * Returns true if the template has visual SVG primitives not covered by any declared layer (NXG-W001).
	 */
	bool has_implicit_background() const noexcept { return data_ ? data_->has_implicit_background : false; }

	/**
	 * Rasterizes the uncovered implicit static background elements (if any).
	 */
	RasterizedBitmap rasterize_implicit_background(double canvas_scale_x = 1.0, double canvas_scale_y = 1.0) const;

private:
	std::shared_ptr<PreparedSvgData> data_;
};

} // namespace naxtv::gc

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
#include <string>
#include <unordered_map>
#include <vector>

#include "modules/gc/core/manifest/manifest_validator.hpp"
#include "modules/gc/core/scene/scene.hpp"
#include "modules/gc/render/rasterizer_svg.hpp"

namespace naxtv::gc {

class TextRasterizer {
public:
	TextRasterizer() = default;
	explicit TextRasterizer(const LoadedTemplate &tpl);

	/**
	 * Creates a TextRasterizer on non-UI threads using only already-cached font aliases (0 Qt font calls).
	 */
	static TextRasterizer from_cached_aliases(const LoadedTemplate &tpl);

	/**
	 * Registers any uncached package fonts into QFontDatabase on the Qt UI thread.
	 * Returns true if any new font was registered (caller may re-mark text layers dirty).
	 */
	static bool register_fonts_on_ui(const LoadedTemplate &tpl);

	/**
	 * Current monotonic generation of registered package fonts.
	 */
	static uint64_t font_registry_generation() noexcept;

	/**
	 * Refreshes family alias mappings from the global FontRegistry cache (O(1), safe on graphics thread).
	 */
	void refresh_aliases_from_cache(const LoadedTemplate &tpl);

	/**
	 * Rasterizes a single `type: "text"` layer into a premultiplied BGRA bitmap
	 * matching its SVG frame bounding box (`layer.rest_bbox`).
	 */
	RasterizedBitmap rasterize_layer(const SceneLayer &layer, double canvas_scale_x = 1.0,
					 double canvas_scale_y = 1.0) const;

private:
	std::unordered_map<std::string, std::string> family_alias_to_real_;
};

} // namespace naxtv::gc

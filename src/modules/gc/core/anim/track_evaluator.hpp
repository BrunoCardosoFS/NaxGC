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
#include <optional>
#include <string_view>

#include "modules/gc/core/manifest/manifest_types.hpp"
#include "modules/gc/core/scene/scene.hpp"
#include "modules/gc/core/util/property_path.hpp"

namespace naxtv::gc {

constexpr uint32_t kInvalidPropHandle = 0xFFFFFFFFu;

constexpr uint32_t make_prop_handle(std::size_t layer_index, PropertyId prop_id) noexcept
{
	return (static_cast<uint32_t>(layer_index) << 8) | static_cast<uint32_t>(prop_id);
}

constexpr std::size_t prop_handle_layer(uint32_t handle) noexcept
{
	return static_cast<std::size_t>(handle >> 8);
}

constexpr PropertyId prop_handle_id(uint32_t handle) noexcept
{
	return static_cast<PropertyId>(handle & 0xFFu);
}

struct ActiveTrackState {
	std::size_t track_index{0};
	std::size_t layer_index{kInvalidLayerIndex};
	PropertyId prop_id{PropertyId::Invalid};
	uint32_t prop_handle{kInvalidPropHandle};
	std::string_view layer;
	std::string_view prop;
	BlendMode blend{BlendMode::Override};
	double start{0.0};
	double duration{0.0};

	std::optional<PropertyValue> captured_from;
	std::optional<PropertyValue> initial_base_value;
	std::optional<PropertyValue> last_evaluated_value;

	bool is_active{false};
	bool is_completed{false};

	static ActiveTrackState init(std::size_t index, const TrackDef &def, const Scene &scene) noexcept;

	/**
	 * Evaluates the track at local_time within the clip.
	 * If local_time < start, returns std::nullopt.
	 * Captures current scene effective value as `from` on first activation if `from` was omitted in manifest.
	 */
	std::optional<PropertyValue> evaluate(const TrackDef &def, double local_time, const Scene &scene);
};

} // namespace naxtv::gc

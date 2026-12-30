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

#include <optional>
#include <string>
#include <string_view>

#include "modules/gc/core/engine/engine_types.hpp"
#include "modules/gc/core/manifest/manifest_types.hpp"

namespace naxtv::gc {

/**
 * Finds a ControlDef by key in `manifest.panel`. Returns nullptr if not found.
 */
const ControlDef *find_control_def(const Manifest &manifest, std::string_view key) noexcept;

/**
 * Validates and coerces `value` against `ctrl` (type, range, color hex string, or dropdown options).
 * Updates `value` in-place (e.g., hex string -> Color) and returns true if valid.
 */
bool coerce_control_value(const ControlDef &ctrl, const Manifest &manifest, PropertyValue &value);

/**
 * Returns the bound PropertyValueKind of `ctrl` if it has binds, or std::nullopt otherwise.
 */
std::optional<PropertyValueKind> get_control_bound_kind(const ControlDef &ctrl, const Manifest &manifest) noexcept;

/**
 * Serializes per-template control values map to a compact JSON string.
 */
std::string serialize_persisted_controls_json(const PersistedControlsByTemplate &by_template);

/**
 * Deserializes a JSON string produced by `serialize_persisted_controls_json`.
 * Never throws; invalid entries are ignored gracefully.
 */
PersistedControlsByTemplate deserialize_persisted_controls_json(std::string_view json_str);

} // namespace naxtv::gc

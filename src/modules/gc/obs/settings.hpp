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

#include <obs-data.h>

#include "modules/gc/core/engine/engine_types.hpp"

namespace naxtv::gc {

constexpr const char *kControlValuesSettingsKey = "naxtv_gc_control_values_json";

/**
 * Loads per-template persisted control values from OBS source settings.
 */
PersistedControlsByTemplate load_persisted_controls(obs_data_t *settings);

/**
 * Saves per-template persisted control values into OBS source settings.
 */
void save_persisted_controls(obs_data_t *settings, const PersistedControlsByTemplate &by_template);

} // namespace naxtv::gc

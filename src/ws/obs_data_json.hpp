/*
NaxGC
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

#include <nlohmann/json.hpp>
#include <obs-data.h>

namespace naxgc::ws {

/**
 * Parses an obs_data_t* into a nlohmann::json object.
 * Returns an empty JSON object if data is null or empty.
 */
nlohmann::json obs_data_to_json(obs_data_t *data);

/**
 * Writes all fields from a JSON object into an existing obs_data_t*.
 * Arrays must contain JSON objects (matching libobs obs_data_array_t constraints).
 */
void json_to_obs_data(const nlohmann::json &j, obs_data_t *out);

} // namespace naxgc::ws

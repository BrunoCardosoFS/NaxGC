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

#include "platform/ws/obs_data_json.hpp"

#include <cstdint>
#include <limits>
#include <memory>

namespace naxtv::ws {

namespace {

struct ObsDataDeleter {
	void operator()(obs_data_t *ptr) const noexcept
	{
		if (ptr) {
			obs_data_release(ptr);
		}
	}
};

struct ObsDataArrayDeleter {
	void operator()(obs_data_array_t *ptr) const noexcept
	{
		if (ptr) {
			obs_data_array_release(ptr);
		}
	}
};

using ObsDataPtr = std::unique_ptr<obs_data_t, ObsDataDeleter>;
using ObsDataArrayPtr = std::unique_ptr<obs_data_array_t, ObsDataArrayDeleter>;

} // namespace

nlohmann::json obs_data_to_json(obs_data_t *data)
{
	if (!data) {
		return nlohmann::json::object();
	}
	const char *raw = obs_data_get_json(data);
	if (!raw || raw[0] == '\0') {
		return nlohmann::json::object();
	}
	nlohmann::json parsed = nlohmann::json::parse(raw, nullptr, false);
	if (parsed.is_discarded() || !parsed.is_object()) {
		return nlohmann::json::object();
	}
	return parsed;
}

void json_to_obs_data(const nlohmann::json &j, obs_data_t *out)
{
	if (!out || !j.is_object()) {
		return;
	}

	for (auto it = j.begin(); it != j.end(); ++it) {
		const char *key = it.key().c_str();
		const nlohmann::json &val = it.value();

		if (val.is_boolean()) {
			obs_data_set_bool(out, key, val.get<bool>());
		} else if (val.is_number_integer()) {
			obs_data_set_int(out, key, val.get<long long>());
		} else if (val.is_number_unsigned()) {
			const auto u = val.get<std::uint64_t>();
			if (u <= static_cast<std::uint64_t>((std::numeric_limits<long long>::max)())) {
				obs_data_set_int(out, key, static_cast<long long>(u));
			} else {
				obs_data_set_double(out, key, static_cast<double>(u));
			}
		} else if (val.is_number_float()) {
			obs_data_set_double(out, key, val.get<double>());
		} else if (val.is_string()) {
			obs_data_set_string(out, key, val.get_ref<const std::string &>().c_str());
		} else if (val.is_object()) {
			ObsDataPtr child(obs_data_create());
			if (child) {
				json_to_obs_data(val, child.get());
				obs_data_set_obj(out, key, child.get());
			}
		} else if (val.is_array()) {
			ObsDataArrayPtr arr(obs_data_array_create());
			if (arr) {
				for (const auto &elem : val) {
					if (!elem.is_object()) {
						continue;
					}
					ObsDataPtr item(obs_data_create());
					if (item) {
						json_to_obs_data(elem, item.get());
						obs_data_array_push_back(arr.get(), item.get());
					}
				}
				obs_data_set_array(out, key, arr.get());
			}
		}
	}
}

} // namespace naxtv::ws

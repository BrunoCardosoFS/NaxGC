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

#include "modules/gc/obs/settings.hpp"

#include <exception>
#include <string>

#include <obs-module.h>

#include "modules/gc/core/engine/control_persistence.hpp"

namespace naxtv::gc {

PersistedControlsByTemplate load_persisted_controls(obs_data_t *settings)
{
	if (!settings) {
		return {};
	}
	try {
		const char *raw = obs_data_get_string(settings, kControlValuesSettingsKey);
		if (!raw || raw[0] == '\0') {
			return {};
		}
		return deserialize_persisted_controls_json(raw);
	} catch (const std::exception &ex) {
		blog(LOG_WARNING, "[NaxTV][GC] Failed to load persisted controls: %s", ex.what());
	} catch (...) {
		blog(LOG_WARNING, "[NaxTV][GC] Failed to load persisted controls: unknown error");
	}
	return {};
}

void save_persisted_controls(obs_data_t *settings, const PersistedControlsByTemplate &by_template)
{
	if (!settings) {
		return;
	}
	try {
		const std::string json_str = serialize_persisted_controls_json(by_template);
		obs_data_set_string(settings, kControlValuesSettingsKey, json_str.c_str());
	} catch (const std::exception &ex) {
		blog(LOG_WARNING, "[NaxTV][GC] Failed to save persisted controls: %s", ex.what());
	} catch (...) {
		blog(LOG_WARNING, "[NaxTV][GC] Failed to save persisted controls: unknown error");
	}
}

} // namespace naxtv::gc

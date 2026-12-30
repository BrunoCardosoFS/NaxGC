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

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include <obs.h>

#include "modules/gc/core/engine/engine.hpp"
#include "modules/gc/core/manifest/manifest_types.hpp"

namespace naxtv::gc {

/**
 * Manages OBS source hotkeys dynamically generated from `manifest.panel` button and toggle controls.
 * Button keys follow `naxtv.gc.<meta.id>.<action>` and toggle keys follow `naxtv.gc.<meta.id>.toggle.<key>`,
 * preserving active `obs_hotkey_id` bindings when reloading the same template.
 */
class SourceHotkeys {
public:
	SourceHotkeys() = default;
	~SourceHotkeys();

	SourceHotkeys(const SourceHotkeys &) = delete;
	SourceHotkeys &operator=(const SourceHotkeys &) = delete;

	void sync_from_manifest(obs_source_t *source, const Manifest *manifest, std::weak_ptr<Engine> engine);
	void clear();

private:
	struct HotkeyEntry {
		obs_hotkey_id id{OBS_INVALID_HOTKEY_ID};
		std::string key;
		std::string description;
		bool is_toggle{false};
		std::string action;
		std::string toggle_key;
		std::weak_ptr<Engine> engine;
	};

	static void hotkey_callback(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed);

	mutable std::mutex mutex_;
	std::unordered_map<std::string, std::unique_ptr<HotkeyEntry>> entries_;
};

} // namespace naxtv::gc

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

#include "modules/gc/obs/hotkeys.hpp"

#include <exception>
#include <unordered_set>
#include <vector>

#include <obs-module.h>

namespace naxtv::gc {

SourceHotkeys::~SourceHotkeys()
{
	clear();
}

void SourceHotkeys::hotkey_callback(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hotkey);
	if (!pressed || !data) {
		return;
	}

	try {
		const auto *entry = static_cast<const HotkeyEntry *>(data);
		if (auto eng = entry->engine.lock()) {
			if (entry->is_toggle) {
				auto res = eng->toggle_control(entry->toggle_key, ChangeOrigin::Hotkey);
				if (res.is_err()) {
					blog(LOG_WARNING, "[NaxTV][GC] Hotkey '%s' toggle '%s' failed: %s",
					     entry->key.c_str(), entry->toggle_key.c_str(),
					     res.error().message.c_str());
				}
			} else {
				auto res = eng->run_action(entry->action, ChangeOrigin::Hotkey);
				if (res.is_err()) {
					blog(LOG_WARNING, "[NaxTV][GC] Hotkey '%s' action '%s' failed: %s",
					     entry->key.c_str(), entry->action.c_str(), res.error().message.c_str());
				}
			}
		}
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in hotkey callback: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in hotkey callback");
	}
}

void SourceHotkeys::sync_from_manifest(obs_source_t *source, const Manifest *manifest, std::weak_ptr<Engine> engine)
{
	std::lock_guard<std::mutex> lock(mutex_);

	if (!source || !manifest || !manifest->panel.has_value()) {
		for (auto &[key, entry] : entries_) {
			if (entry && entry->id != OBS_INVALID_HOTKEY_ID) {
				obs_hotkey_unregister(entry->id);
			}
		}
		entries_.clear();
		return;
	}

	struct DesiredHotkey {
		std::string key;
		std::string description;
		bool is_toggle{false};
		std::string action;
		std::string toggle_key;
	};

	std::vector<DesiredHotkey> desired;
	std::unordered_set<std::string> desired_keys;

	for (const auto &sec : manifest->panel->sections) {
		for (const auto &ctrl : sec.controls) {
			if (ctrl.hotkey.empty()) {
				continue;
			}
			if (ctrl.type == ControlType::Button && !ctrl.action.empty()) {
				const std::string hk_key = "naxtv.gc." + manifest->meta.id + "." + ctrl.action;
				if (!desired_keys.insert(hk_key).second) {
					continue;
				}
				desired.push_back(DesiredHotkey{hk_key, ctrl.hotkey, false, ctrl.action, {}});
			} else if (ctrl.type == ControlType::Toggle && !ctrl.key.empty()) {
				const std::string hk_key = "naxtv.gc." + manifest->meta.id + ".toggle." + ctrl.key;
				if (!desired_keys.insert(hk_key).second) {
					continue;
				}
				desired.push_back(DesiredHotkey{hk_key, ctrl.hotkey, true, {}, ctrl.key});
			}
		}
	}

	// Unregister keys no longer present
	for (auto it = entries_.begin(); it != entries_.end();) {
		if (desired_keys.find(it->first) == desired_keys.end()) {
			if (it->second && it->second->id != OBS_INVALID_HOTKEY_ID) {
				obs_hotkey_unregister(it->second->id);
			}
			it = entries_.erase(it);
		} else {
			++it;
		}
	}

	// Register new keys or preserve existing ones
	for (const auto &d : desired) {
		auto existing = entries_.find(d.key);
		if (existing != entries_.end() && existing->second) {
			HotkeyEntry &entry = *existing->second;
			entry.is_toggle = d.is_toggle;
			entry.action = d.action;
			entry.toggle_key = d.toggle_key;
			entry.engine = engine;
			if (entry.description != d.description) {
				entry.description = d.description;
				if (entry.id != OBS_INVALID_HOTKEY_ID) {
					obs_hotkey_set_description(entry.id, entry.description.c_str());
				}
			}
			continue;
		}

		auto entry = std::make_unique<HotkeyEntry>();
		entry->key = d.key;
		entry->description = d.description;
		entry->is_toggle = d.is_toggle;
		entry->action = d.action;
		entry->toggle_key = d.toggle_key;
		entry->engine = engine;

		entry->id = obs_hotkey_register_source(source, entry->key.c_str(), entry->description.c_str(),
						       &SourceHotkeys::hotkey_callback, entry.get());
		if (entry->id == OBS_INVALID_HOTKEY_ID) {
			blog(LOG_WARNING, "[NaxTV][GC] Failed to register hotkey '%s'", entry->key.c_str());
			continue;
		}

		entries_.emplace(d.key, std::move(entry));
	}
}

void SourceHotkeys::clear()
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto &[key, entry] : entries_) {
		if (entry && entry->id != OBS_INVALID_HOTKEY_ID) {
			obs_hotkey_unregister(entry->id);
			entry->id = OBS_INVALID_HOTKEY_ID;
		}
	}
	entries_.clear();
}

} // namespace naxtv::gc

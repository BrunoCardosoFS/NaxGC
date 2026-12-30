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
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "modules/gc/core/manifest/manifest_types.hpp"
#include "common/util/result.hpp"

namespace naxtv::gc {

enum class ChangeOrigin {
	Ui,
	WebSocket,
	Action,
	State,
	Hotkey,
	System,
};

enum class ClipFinishReason {
	End,
	Stopped,
};

struct ControlKeyValue {
	std::string key_or_path;
	bool is_property_path{false};
	PropertyValue value;
};

using ControlValueMap = std::map<std::string, PropertyValue, std::less<>>;
using PersistedControlsByTemplate = std::unordered_map<std::string, ControlValueMap>;

struct TemplateInfo {
	bool loaded{false};
	std::string id;
	std::string name;
	std::string version;
	std::filesystem::path directory;
};

struct Snapshot {
	std::string template_id;
	std::string template_name;
	ControlValueMap controls;
	std::vector<std::string> active_clips;
	uint64_t tick_index{0};
	uint64_t template_generation{0};
};

struct StateChangedEvent {
	std::string key;
	std::string path;
	PropertyValue value;
	ChangeOrigin origin{ChangeOrigin::Ui};
};

struct ClipStartedEvent {
	std::string clip;
	std::optional<std::string> parent;
};

struct ClipFinishedEvent {
	std::string clip;
	ClipFinishReason reason{ClipFinishReason::End};
};

struct TemplateLoadedEvent {
	std::string template_id;
	std::string template_name;
	uint64_t generation{0};
	std::vector<Diagnostic> warnings;
};

struct TemplateErrorEvent {
	std::vector<Diagnostic> errors;
};

using EngineEvent =
	std::variant<StateChangedEvent, ClipStartedEvent, ClipFinishedEvent, TemplateLoadedEvent, TemplateErrorEvent>;

class EventSink {
public:
	virtual ~EventSink() = default;
	virtual void on_engine_event(const EngineEvent &event) = 0;
};

} // namespace naxtv::gc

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

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "modules/gc/core/engine/engine.hpp"
#include "modules/gc/core/engine/engine_types.hpp"
#include "common/util/result.hpp"

namespace naxtv::gc::ws {

inline constexpr std::array<const char *, 13> kWsRequestNames = {
	"gc.get_state",   "gc.set",           "gc.set_many",        "gc.take",           "gc.action",
	"gc.play",        "gc.stop",          "gc.apply_state",     "gc.load_template",  "gc.reload_template",
	"gc.reset_controls", "gc.list_sources", "gc.list_templates",
};

struct WsSourceInfo {
	uint64_t instance_id{0};
	std::string name;
	std::shared_ptr<Engine> engine;
};

struct WsTemplateInfo {
	std::string id;
	std::string name;
	std::string version;
};

/**
 * Abstract host interface decoupling pure WebSocket protocol handling/testing
 * from OBS SourceRegistry and obs_source_t lifecycle.
 */
class WsSourceHost {
public:
	virtual ~WsSourceHost() = default;

	virtual std::vector<WsSourceInfo> list_sources() const = 0;
	virtual std::optional<WsSourceInfo> find_source_by_name(std::string_view name) const = 0;

	virtual std::vector<WsTemplateInfo> list_known_templates() const = 0;
	virtual Result<std::filesystem::path> resolve_allowed_template_by_id(std::string_view id) const = 0;
	virtual Result<std::filesystem::path> resolve_allowed_template_by_path(std::string_view raw_path) const = 0;
	virtual Result<void> load_template_on_source(uint64_t instance_id, const std::filesystem::path &dir) = 0;
};

struct SerializedWsEvent {
	std::string event_type;
	nlohmann::json data;
};

/**
 * Converts a core EngineEvent into an obs-websocket VendorEvent payload.
 * All arrays are serialized as array<object> for libobs obs_data_t compatibility.
 */
SerializedWsEvent serialize_engine_event(std::string_view source_name, const EngineEvent &event);

/**
 * Pure JSON dispatcher for all GC module requests ('gc.*') under vendor 'naxtv'.
 * Thread-safe as long as the provided WsSourceHost and Engine instances are thread-safe.
 */
class WsDispatcher {
public:
	explicit WsDispatcher(WsSourceHost &host) noexcept : host_(host) {}

	nlohmann::json handle_request(std::string_view request_type, const nlohmann::json &request_data);

private:
	Result<WsSourceInfo> resolve_source(const nlohmann::json &request_data) const;

	nlohmann::json handle_get_state(const nlohmann::json &request_data) const;
	nlohmann::json handle_set(const nlohmann::json &request_data);
	nlohmann::json handle_set_many(const nlohmann::json &request_data);
	nlohmann::json handle_take(const nlohmann::json &request_data);
	nlohmann::json handle_action(const nlohmann::json &request_data);
	nlohmann::json handle_play(const nlohmann::json &request_data);
	nlohmann::json handle_stop(const nlohmann::json &request_data);
	nlohmann::json handle_apply_state(const nlohmann::json &request_data);
	nlohmann::json handle_load_template(const nlohmann::json &request_data);
	nlohmann::json handle_reload_template(const nlohmann::json &request_data);
	nlohmann::json handle_reset_controls(const nlohmann::json &request_data);
	nlohmann::json handle_list_sources() const;
	nlohmann::json handle_list_templates() const;

	WsSourceHost &host_;
};

} // namespace naxtv::gc::ws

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

#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace naxtv::ws {

inline constexpr const char *kVendorName = "naxtv";

struct ModuleWsInfo {
	std::string id;
	std::string display_name;
	std::string version;
	std::string description;
	std::vector<std::string> requests;
};

using WsRequestHandler = std::function<nlohmann::json(const nlohmann::json &)>;
using ModuleInfoProvider = std::function<std::vector<ModuleWsInfo>()>;

/**
 * Pure JSON request router for the unified 'naxtv' obs-websocket vendor.
 * Provides built-in 'system.get_info' and 'system.list_modules' routes and
 * delegates module requests (e.g. 'gc.*', 'layout.*') to registered handlers.
 * Thread-safe and testable without OBS.
 */
class WsRouter {
public:
	explicit WsRouter(std::string plugin_version = "0.1.0", ModuleInfoProvider module_info_provider = {});

	void set_plugin_version(std::string version);
	void set_module_info_provider(ModuleInfoProvider provider);

	bool register_route(std::string request_type, WsRequestHandler handler);
	bool unregister_route(std::string_view request_type);

	std::vector<std::string> list_routes() const;

	nlohmann::json dispatch(std::string_view request_type, const nlohmann::json &request_data) const;

private:
	void register_builtin_routes();
	nlohmann::json handle_system_get_info() const;
	nlohmann::json handle_system_list_modules() const;

	mutable std::mutex mutex_;
	std::string plugin_version_;
	ModuleInfoProvider module_info_provider_;
	std::unordered_map<std::string, WsRequestHandler> routes_;
};

} // namespace naxtv::ws

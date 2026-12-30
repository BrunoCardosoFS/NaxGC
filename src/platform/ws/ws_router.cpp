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

#include "platform/ws/ws_router.hpp"

#include <algorithm>
#include <exception>
#include <utility>

namespace naxtv::ws {

namespace {

nlohmann::json make_error(std::string_view code, std::string_view message)
{
	return nlohmann::json{
		{"ok", false},
		{"error", {{"code", code}, {"message", message}}},
	};
}

} // namespace

WsRouter::WsRouter(std::string plugin_version, ModuleInfoProvider module_info_provider)
	: plugin_version_(std::move(plugin_version)),
	  module_info_provider_(std::move(module_info_provider))
{
	register_builtin_routes();
}

void WsRouter::register_builtin_routes()
{
	routes_.emplace("system.get_info", [this](const nlohmann::json &) { return handle_system_get_info(); });
	routes_.emplace("system.list_modules", [this](const nlohmann::json &) { return handle_system_list_modules(); });
}

void WsRouter::set_plugin_version(std::string version)
{
	std::lock_guard<std::mutex> lock(mutex_);
	plugin_version_ = std::move(version);
}

void WsRouter::set_module_info_provider(ModuleInfoProvider provider)
{
	std::lock_guard<std::mutex> lock(mutex_);
	module_info_provider_ = std::move(provider);
}

bool WsRouter::register_route(std::string request_type, WsRequestHandler handler)
{
	if (request_type.empty() || !handler) {
		return false;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	auto [it, inserted] = routes_.emplace(std::move(request_type), std::move(handler));
	(void)it;
	return inserted;
}

bool WsRouter::unregister_route(std::string_view request_type)
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto it = routes_.find(std::string(request_type));
	if (it == routes_.end()) {
		return false;
	}
	routes_.erase(it);
	return true;
}

std::vector<std::string> WsRouter::list_routes() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	std::vector<std::string> out;
	out.reserve(routes_.size());
	for (const auto &[name, handler] : routes_) {
		(void)handler;
		out.push_back(name);
	}
	std::sort(out.begin(), out.end());
	return out;
}

nlohmann::json WsRouter::dispatch(std::string_view request_type, const nlohmann::json &request_data) const
{
	WsRequestHandler handler;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		auto it = routes_.find(std::string(request_type));
		if (it == routes_.end() || !it->second) {
			return make_error("NXT-W001", "unknown request '" + std::string(request_type) + "'");
		}
		handler = it->second;
	}

	try {
		return handler(request_data);
	} catch (const std::exception &) {
		return make_error("NXT-W002", "internal error");
	} catch (...) {
		return make_error("NXT-W002", "internal error");
	}
}

nlohmann::json WsRouter::handle_system_get_info() const
{
	std::string version_copy;
	ModuleInfoProvider provider;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		version_copy = plugin_version_;
		provider = module_info_provider_;
	}

	nlohmann::json modules_arr = nlohmann::json::array();
	if (provider) {
		for (const auto &mod : provider()) {
			modules_arr.push_back(nlohmann::json{
				{"id", mod.id},
				{"displayName", mod.display_name},
				{"version", mod.version},
				{"description", mod.description},
			});
		}
	}

	return nlohmann::json{
		{"ok", true},
		{"name", "NaxTV"},
		{"vendor", kVendorName},
		{"version", std::move(version_copy)},
		{"modules", std::move(modules_arr)},
	};
}

nlohmann::json WsRouter::handle_system_list_modules() const
{
	ModuleInfoProvider provider;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		provider = module_info_provider_;
	}

	nlohmann::json modules_arr = nlohmann::json::array();
	if (provider) {
		for (const auto &mod : provider()) {
			// Array-of-objects for libobs obs_data_array_t compatibility
			nlohmann::json reqs_arr = nlohmann::json::array();
			for (const auto &req_name : mod.requests) {
				reqs_arr.push_back(nlohmann::json{{"name", req_name}});
			}
			modules_arr.push_back(nlohmann::json{
				{"id", mod.id},
				{"displayName", mod.display_name},
				{"version", mod.version},
				{"description", mod.description},
				{"requests", std::move(reqs_arr)},
			});
		}
	}

	return nlohmann::json{
		{"ok", true},
		{"modules", std::move(modules_arr)},
	};
}

} // namespace naxtv::ws

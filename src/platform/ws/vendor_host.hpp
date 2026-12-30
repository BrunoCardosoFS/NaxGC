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

#include <nlohmann/json.hpp>
#include <obs-frontend-api.h>
#include <obs-websocket-api.h>

#include "platform/ws/ws_router.hpp"

namespace naxtv::ws {

/**
 * Owns the single 'naxtv' obs-websocket vendor registration, routes namespaced
 * requests via WsRouter, and dispatches all module events through a shared
 * asynchronous relay thread (never touching JSON/obs_data_t in video_tick).
 */
class VendorHost {
public:
	static VendorHost &instance();

	void set_plugin_version(std::string version);

	void start_listening();
	void shutdown();

	bool register_request(const std::string &request_type, WsRequestHandler handler);
	void unregister_request(const std::string &request_type);

	void emit_event(std::string event_type, nlohmann::json data);

	struct DeferredEvent {
		std::string event_type;
		nlohmann::json data;
	};
	using DeferredEventBuilder = std::function<DeferredEvent()>;

	/**
	 * Enqueues an event whose JSON serialization is deferred to the shared
	 * relay worker thread so video_tick never performs JSON allocations.
	 */
	void emit_event_deferred(DeferredEventBuilder builder);

private:
	class SharedEventRelay;

	struct RequestBinding {
		std::string request_type;
		VendorHost *host{nullptr};
	};

	VendorHost() = default;
	~VendorHost();

	VendorHost(const VendorHost &) = delete;
	VendorHost &operator=(const VendorHost &) = delete;

	void start_vendor_runtime();
	void stop_vendor_runtime();
	void register_obs_binding(const std::string &request_type);
	void unregister_obs_binding(const std::string &request_type);
	std::vector<ModuleWsInfo> collect_module_ws_info() const;

	static void on_frontend_event(enum obs_frontend_event event, void *priv_data);
	static void on_vendor_request(obs_data_t *request_data, obs_data_t *response_data, void *priv_data);

	std::mutex mutex_;
	bool frontend_hook_registered_{false};
	bool initialized_{false};
	std::string plugin_version_{"0.1.0"};
	obs_websocket_vendor vendor_{nullptr};
	WsRouter router_;
	std::unordered_map<std::string, std::unique_ptr<RequestBinding>> bindings_;
	std::shared_ptr<SharedEventRelay> relay_;
};

} // namespace naxtv::ws

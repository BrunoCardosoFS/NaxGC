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

#include "platform/ws/vendor_host.hpp"

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <thread>
#include <utility>
#include <vector>

#include <obs-frontend-api.h>
#include <obs-module.h>

#include "platform/module_registry.hpp"
#include "platform/ws/obs_data_json.hpp"

namespace naxtv::ws {

namespace {

constexpr std::size_t kMaxRelayQueueSize = 2048;

struct ObsDataDeleter {
	void operator()(obs_data_t *ptr) const noexcept
	{
		if (ptr) {
			obs_data_release(ptr);
		}
	}
};

using ObsDataPtr = std::unique_ptr<obs_data_t, ObsDataDeleter>;

struct QueuedEvent {
	std::string event_type;
	nlohmann::json data;
	VendorHost::DeferredEventBuilder builder;
};

} // namespace

class VendorHost::SharedEventRelay {
public:
	explicit SharedEventRelay(obs_websocket_vendor vendor) : vendor_(vendor)
	{
		worker_ = std::thread(&SharedEventRelay::run, this);
	}

	~SharedEventRelay() { stop(); }

	SharedEventRelay(const SharedEventRelay &) = delete;
	SharedEventRelay &operator=(const SharedEventRelay &) = delete;

	void enqueue(std::string event_type, nlohmann::json data)
	{
		enqueue_item(QueuedEvent{std::move(event_type), std::move(data), {}});
	}

	void enqueue_deferred(VendorHost::DeferredEventBuilder builder)
	{
		if (!builder) {
			return;
		}
		enqueue_item(QueuedEvent{{}, {}, std::move(builder)});
	}

	void enqueue_item(QueuedEvent item)
	{
		bool dropped = false;
		std::size_t dropped_snapshot = 0;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			if (stop_) {
				return;
			}
			if (queue_.size() >= kMaxRelayQueueSize) {
				queue_.pop_front();
				dropped = true;
				++dropped_count_;
				dropped_snapshot = dropped_count_;
			}
			queue_.push_back(std::move(item));
		}
		if (dropped && (dropped_snapshot == 1 || (dropped_snapshot % 100) == 0)) {
			blog(LOG_WARNING, "[NaxTV] WebSocket event relay queue saturated; dropped %zu event(s)",
			     dropped_snapshot);
		}
		cv_.notify_one();
	}

	void stop()
	{
		{
			std::lock_guard<std::mutex> lock(mutex_);
			if (stop_) {
				return;
			}
			stop_ = true;
			queue_.clear();
		}
		cv_.notify_all();
		if (worker_.joinable()) {
			worker_.join();
		}
	}

private:
	void run()
	{
		for (;;) {
			QueuedEvent item;
			{
				std::unique_lock<std::mutex> lock(mutex_);
				cv_.wait(lock, [this]() { return stop_ || !queue_.empty(); });
				if (stop_) {
					return;
				}
				item = std::move(queue_.front());
				queue_.pop_front();
			}

			try {
				if (item.builder) {
					VendorHost::DeferredEvent built = item.builder();
					item.event_type = std::move(built.event_type);
					item.data = std::move(built.data);
				}
				ObsDataPtr data(obs_data_create());
				if (data) {
					json_to_obs_data(item.data, data.get());
					obs_websocket_vendor_emit_event(vendor_, item.event_type.c_str(), data.get());
				}
			} catch (const std::exception &ex) {
				blog(LOG_ERROR, "[NaxTV] Exception emitting WebSocket event '%s': %s",
				     item.event_type.c_str(), ex.what());
			} catch (...) {
				blog(LOG_ERROR, "[NaxTV] Unknown exception emitting WebSocket event '%s'",
				     item.event_type.c_str());
			}
		}
	}

	obs_websocket_vendor vendor_{nullptr};
	std::mutex mutex_;
	std::condition_variable cv_;
	std::deque<QueuedEvent> queue_;
	std::size_t dropped_count_{0};
	bool stop_{false};
	std::thread worker_;
};

VendorHost &VendorHost::instance()
{
	static VendorHost host;
	return host;
}

VendorHost::~VendorHost()
{
	shutdown();
}

void VendorHost::set_plugin_version(std::string version)
{
	std::lock_guard<std::mutex> lock(mutex_);
	plugin_version_ = std::move(version);
	router_.set_plugin_version(plugin_version_);
}

void VendorHost::on_frontend_event(enum obs_frontend_event event, void *priv_data)
{
	auto *self = static_cast<VendorHost *>(priv_data);
	if (!self) {
		return;
	}
	try {
		if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
			self->start_vendor_runtime();
		} else if (event == OBS_FRONTEND_EVENT_EXIT) {
			self->stop_vendor_runtime();
		}
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV] Exception in WebSocket frontend callback: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV] Unknown exception in WebSocket frontend callback");
	}
}

void VendorHost::on_vendor_request(obs_data_t *request_data, obs_data_t *response_data, void *priv_data)
{
	if (!response_data) {
		return;
	}
	try {
		const auto *binding = static_cast<const RequestBinding *>(priv_data);
		if (!binding || !binding->host) {
			json_to_obs_data(nlohmann::json{{"ok", false},
							{"error",
							 {{"code", "NXT-W002"},
							  {"message", "WebSocket vendor host unavailable"}}}},
					 response_data);
			return;
		}
		const nlohmann::json req_json = obs_data_to_json(request_data);
		const nlohmann::json resp_json = binding->host->router_.dispatch(binding->request_type, req_json);
		json_to_obs_data(resp_json, response_data);
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV] Exception handling obs-websocket request: %s", ex.what());
		json_to_obs_data(nlohmann::json{{"ok", false},
						{"error", {{"code", "NXT-W002"}, {"message", "internal error"}}}},
				 response_data);
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV] Unknown exception handling obs-websocket request");
		json_to_obs_data(nlohmann::json{{"ok", false},
						{"error", {{"code", "NXT-W002"}, {"message", "internal error"}}}},
				 response_data);
	}
}

void VendorHost::start_listening()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (frontend_hook_registered_) {
		return;
	}
	obs_frontend_add_event_callback(&VendorHost::on_frontend_event, this);
	frontend_hook_registered_ = true;
}

void VendorHost::shutdown()
{
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (frontend_hook_registered_) {
			obs_frontend_remove_event_callback(&VendorHost::on_frontend_event, this);
			frontend_hook_registered_ = false;
		}
	}
	stop_vendor_runtime();
}

void VendorHost::start_vendor_runtime()
{
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (initialized_) {
			return;
		}

		obs_websocket_vendor vendor = obs_websocket_register_vendor(kVendorName);
		if (!vendor) {
			blog(LOG_WARNING, "[NaxTV] obs-websocket vendor API unavailable; WebSocket control disabled");
			return;
		}

		vendor_ = vendor;
		router_.set_plugin_version(plugin_version_);
		router_.set_module_info_provider([this]() { return collect_module_ws_info(); });
		relay_ = std::make_shared<SharedEventRelay>(vendor);

		register_obs_binding("system.get_info");
		register_obs_binding("system.list_modules");
		initialized_ = true;
	}

	ModuleRegistry::instance().register_ws_all(*this);

	const std::size_t route_count = router_.list_routes().size();
	blog(LOG_INFO, "[NaxTV] obs-websocket vendor '%s' registered (%zu requests)", kVendorName, route_count);
}

void VendorHost::stop_vendor_runtime()
{
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (!initialized_) {
			return;
		}
	}

	ModuleRegistry::instance().unregister_ws_all(*this);

	std::shared_ptr<SharedEventRelay> relay_to_stop;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (!initialized_) {
			return;
		}
		initialized_ = false;

		if (vendor_) {
			for (const auto &[req_name, binding] : bindings_) {
				(void)binding;
				obs_websocket_vendor_unregister_request(vendor_, req_name.c_str());
			}
		}
		bindings_.clear();
		vendor_ = nullptr;
		relay_to_stop = std::move(relay_);
	}

	if (relay_to_stop) {
		relay_to_stop->stop();
	}
}

void VendorHost::register_obs_binding(const std::string &request_type)
{
	if (!vendor_) {
		return;
	}
	auto binding = std::make_unique<RequestBinding>(RequestBinding{request_type, this});
	if (!obs_websocket_vendor_register_request(vendor_, request_type.c_str(), &VendorHost::on_vendor_request,
						   binding.get())) {
		blog(LOG_WARNING, "[NaxTV] Failed to register obs-websocket request '%s'", request_type.c_str());
		return;
	}
	bindings_.emplace(request_type, std::move(binding));
}

void VendorHost::unregister_obs_binding(const std::string &request_type)
{
	auto it = bindings_.find(request_type);
	if (it == bindings_.end()) {
		return;
	}
	if (vendor_) {
		obs_websocket_vendor_unregister_request(vendor_, request_type.c_str());
	}
	bindings_.erase(it);
}

bool VendorHost::register_request(const std::string &request_type, WsRequestHandler handler)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!vendor_ || !initialized_) {
		return false;
	}
	if (!router_.register_route(request_type, std::move(handler))) {
		blog(LOG_WARNING, "[NaxTV] WebSocket route '%s' already registered or invalid", request_type.c_str());
		return false;
	}
	register_obs_binding(request_type);
	return true;
}

void VendorHost::unregister_request(const std::string &request_type)
{
	std::lock_guard<std::mutex> lock(mutex_);
	unregister_obs_binding(request_type);
	router_.unregister_route(request_type);
}

void VendorHost::emit_event(std::string event_type, nlohmann::json data)
{
	std::shared_ptr<SharedEventRelay> relay_copy;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		relay_copy = relay_;
	}
	if (relay_copy) {
		relay_copy->enqueue(std::move(event_type), std::move(data));
	}
}

void VendorHost::emit_event_deferred(DeferredEventBuilder builder)
{
	if (!builder) {
		return;
	}
	std::shared_ptr<SharedEventRelay> relay_copy;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		relay_copy = relay_;
	}
	if (relay_copy) {
		relay_copy->enqueue_deferred(std::move(builder));
	}
}

std::vector<ModuleWsInfo> VendorHost::collect_module_ws_info() const
{
	const auto descs = ModuleRegistry::instance().descriptors();
	const auto all_routes = router_.list_routes();

	std::vector<ModuleWsInfo> out;
	out.reserve(descs.size());
	for (const auto &d : descs) {
		ModuleWsInfo info;
		info.id = d.id;
		info.display_name = d.display_name;
		info.version = d.version;
		info.description = d.description;

		const std::string prefix = d.id + ".";
		for (const auto &route : all_routes) {
			if (route.rfind(prefix, 0) == 0) {
				info.requests.push_back(route);
			}
		}
		out.push_back(std::move(info));
	}
	return out;
}

} // namespace naxtv::ws

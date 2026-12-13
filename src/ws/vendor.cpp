/*
NaxGC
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

#include "ws/vendor.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs-websocket-api.h>

#include "core/engine/engine.hpp"
#include "core/engine/engine_types.hpp"
#include "obs/source_registry.hpp"
#include "ws/obs_data_json.hpp"
#include "ws/requests.hpp"
#include "ws/ws_protocol.hpp"

namespace naxgc::ws {

namespace {

constexpr std::size_t kMaxRelayQueueSize = 2048;

struct QueuedWsEvent {
	std::string source_name;
	EngineEvent event;
};

struct ObsDataDeleter {
	void operator()(obs_data_t *ptr) const noexcept
	{
		if (ptr) {
			obs_data_release(ptr);
		}
	}
};

using ObsDataPtr = std::unique_ptr<obs_data_t, ObsDataDeleter>;

/**
 * Dedicated off-graphics-thread relay for obs-websocket VendorEvents.
 * Ensures video_tick never performs JSON serialization or obs_data_t allocations.
 */
class WsEventRelay {
public:
	explicit WsEventRelay(obs_websocket_vendor vendor) : vendor_(vendor)
	{
		worker_ = std::thread(&WsEventRelay::run, this);
	}

	~WsEventRelay() { stop(); }

	WsEventRelay(const WsEventRelay &) = delete;
	WsEventRelay &operator=(const WsEventRelay &) = delete;

	void enqueue(std::string source_name, const EngineEvent &event)
	{
		bool dropped = false;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			if (stop_) {
				return;
			}
			if (queue_.size() >= kMaxRelayQueueSize) {
				queue_.pop_front();
				dropped = true;
				++dropped_count_;
			}
			queue_.push_back(QueuedWsEvent{std::move(source_name), event});
		}
		if (dropped && (dropped_count_ == 1 || (dropped_count_ % 100) == 0)) {
			blog(LOG_WARNING, "[NaxGC] WebSocket event relay queue saturated; dropped %zu event(s)",
			     dropped_count_);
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
			QueuedWsEvent item;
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
				const SerializedWsEvent serialized =
					serialize_engine_event(item.source_name, item.event);
				ObsDataPtr data(obs_data_create());
				if (data) {
					json_to_obs_data(serialized.data, data.get());
					obs_websocket_vendor_emit_event(vendor_, serialized.event_type.c_str(),
									data.get());
				}
			} catch (const std::exception &ex) {
				blog(LOG_ERROR, "[NaxGC] Exception emitting WebSocket event: %s", ex.what());
			} catch (...) {
				blog(LOG_ERROR, "[NaxGC] Unknown exception emitting WebSocket event");
			}
		}
	}

	obs_websocket_vendor vendor_{nullptr};
	std::mutex mutex_;
	std::condition_variable cv_;
	std::deque<QueuedWsEvent> queue_;
	std::size_t dropped_count_{0};
	bool stop_{false};
	std::thread worker_;
};

class WsSourceEventSink final : public EventSink {
public:
	WsSourceEventSink(std::string source_name, std::shared_ptr<WsEventRelay> relay)
		: source_name_(std::move(source_name)),
		  relay_(std::move(relay))
	{
	}

	void set_source_name(std::string new_name)
	{
		std::lock_guard<std::mutex> lock(name_mutex_);
		source_name_ = std::move(new_name);
	}

	void on_engine_event(const EngineEvent &event) override
	{
		auto relay = relay_;
		if (!relay) {
			return;
		}
		std::string name_copy;
		{
			std::lock_guard<std::mutex> lock(name_mutex_);
			name_copy = source_name_;
		}
		relay->enqueue(std::move(name_copy), event);
	}

private:
	mutable std::mutex name_mutex_;
	std::string source_name_;
	std::shared_ptr<WsEventRelay> relay_;
};

class WsRegistryWatcher final : public SourceRegistryListener {
public:
	explicit WsRegistryWatcher(std::shared_ptr<WsEventRelay> relay) : relay_(std::move(relay)) {}

	void attach_existing_sources()
	{
		for (const auto &rec : SourceRegistry::instance().list_sources()) {
			if (rec) {
				attach_record(rec);
			}
		}
	}

	void detach_all()
	{
		std::unordered_map<uint64_t, AttachedSink> to_detach;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			to_detach.swap(sinks_);
		}
		for (auto &[id, entry] : to_detach) {
			(void)id;
			if (auto eng = entry.engine.lock()) {
				eng->unsubscribe(entry.sink.get());
			}
		}
	}

	void on_source_added(uint64_t instance_id) override
	{
		if (auto rec = SourceRegistry::instance().find_by_id(instance_id)) {
			attach_record(rec);
		}
	}

	void on_source_removed(uint64_t instance_id) override
	{
		AttachedSink removed;
		bool found = false;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			auto it = sinks_.find(instance_id);
			if (it != sinks_.end()) {
				removed = std::move(it->second);
				sinks_.erase(it);
				found = true;
			}
		}
		if (found) {
			if (auto eng = removed.engine.lock()) {
				eng->unsubscribe(removed.sink.get());
			}
		}
	}

	void on_source_renamed(uint64_t instance_id, const std::string &new_name) override
	{
		std::shared_ptr<WsSourceEventSink> sink;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			auto it = sinks_.find(instance_id);
			if (it != sinks_.end()) {
				sink = it->second.sink;
			}
		}
		if (sink) {
			sink->set_source_name(new_name);
		}
	}

	void on_source_template_path_changed(uint64_t, const std::string &) override {}

private:
	struct AttachedSink {
		std::weak_ptr<Engine> engine;
		std::shared_ptr<WsSourceEventSink> sink;
	};

	void attach_record(const std::shared_ptr<SourceRecord> &rec)
	{
		if (!rec || !rec->engine || !relay_) {
			return;
		}
		auto sink = std::make_shared<WsSourceEventSink>(rec->get_name(), relay_);
		{
			std::lock_guard<std::mutex> lock(mutex_);
			if (sinks_.find(rec->instance_id) != sinks_.end()) {
				return;
			}
			sinks_.emplace(rec->instance_id, AttachedSink{rec->engine, sink});
		}
		rec->engine->subscribe(sink.get());
	}

	std::shared_ptr<WsEventRelay> relay_;
	std::mutex mutex_;
	std::unordered_map<uint64_t, AttachedSink> sinks_;
};

struct VendorRuntime {
	std::mutex mutex;
	bool frontend_hook_registered{false};
	bool initialized{false};
	obs_websocket_vendor vendor{nullptr};
	std::unique_ptr<ObsWsSourceHost> host;
	std::unique_ptr<WsDispatcher> dispatcher;
	std::shared_ptr<WsEventRelay> relay;
	std::unique_ptr<WsRegistryWatcher> watcher;
};

VendorRuntime &runtime()
{
	static VendorRuntime rt;
	return rt;
}

void shutdown_vendor_runtime()
{
	obs_websocket_vendor vendor_to_unreg = nullptr;
	std::unique_ptr<WsRegistryWatcher> watcher_to_destroy;
	std::shared_ptr<WsEventRelay> relay_to_stop;
	std::unique_ptr<WsDispatcher> dispatcher_to_destroy;
	std::unique_ptr<ObsWsSourceHost> host_to_destroy;

	{
		auto &rt = runtime();
		std::lock_guard<std::mutex> lock(rt.mutex);
		if (!rt.initialized) {
			return;
		}
		rt.initialized = false;
		vendor_to_unreg = rt.vendor;
		rt.vendor = nullptr;
		watcher_to_destroy = std::move(rt.watcher);
		relay_to_stop = std::move(rt.relay);
		dispatcher_to_destroy = std::move(rt.dispatcher);
		host_to_destroy = std::move(rt.host);
	}

	if (watcher_to_destroy) {
		SourceRegistry::instance().unsubscribe(watcher_to_destroy.get());
		watcher_to_destroy->detach_all();
		watcher_to_destroy.reset();
	}

	if (vendor_to_unreg) {
		unregister_ws_requests(vendor_to_unreg);
	}

	if (relay_to_stop) {
		relay_to_stop->stop();
		relay_to_stop.reset();
	}

	dispatcher_to_destroy.reset();
	host_to_destroy.reset();
}

void start_vendor_runtime()
{
	auto &rt = runtime();
	std::lock_guard<std::mutex> lock(rt.mutex);
	if (rt.initialized) {
		return;
	}

	obs_websocket_vendor vendor = obs_websocket_register_vendor("naxgc");
	if (!vendor) {
		blog(LOG_WARNING, "[NaxGC] obs-websocket vendor API unavailable; WebSocket control disabled");
		return;
	}

	rt.vendor = vendor;
	rt.host = std::make_unique<ObsWsSourceHost>();
	rt.dispatcher = std::make_unique<WsDispatcher>(*rt.host);
	rt.relay = std::make_shared<WsEventRelay>(vendor);
	rt.watcher = std::make_unique<WsRegistryWatcher>(rt.relay);

	register_ws_requests(vendor, rt.dispatcher.get());
	SourceRegistry::instance().subscribe(rt.watcher.get());
	rt.watcher->attach_existing_sources();
	rt.initialized = true;

	blog(LOG_INFO, "[NaxGC] obs-websocket vendor 'naxgc' registered (%zu requests)", kWsRequestNames.size());
}

void on_frontend_event(enum obs_frontend_event event, void *)
{
	try {
		if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
			start_vendor_runtime();
		} else if (event == OBS_FRONTEND_EVENT_EXIT) {
			shutdown_vendor_runtime();
		}
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxGC] Exception in WebSocket frontend callback: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxGC] Unknown exception in WebSocket frontend callback");
	}
}

} // namespace

void register_vendor()
{
	auto &rt = runtime();
	std::lock_guard<std::mutex> lock(rt.mutex);
	if (rt.frontend_hook_registered) {
		return;
	}
	obs_frontend_add_event_callback(&on_frontend_event, nullptr);
	rt.frontend_hook_registered = true;
}

void unregister_vendor()
{
	{
		auto &rt = runtime();
		std::lock_guard<std::mutex> lock(rt.mutex);
		if (rt.frontend_hook_registered) {
			obs_frontend_remove_event_callback(&on_frontend_event, nullptr);
			rt.frontend_hook_registered = false;
		}
	}
	shutdown_vendor_runtime();
}

} // namespace naxgc::ws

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

#include "modules/gc/ws/gc_ws_bridge.hpp"

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "modules/gc/obs/source_registry.hpp"
#include "platform/ws/vendor_host.hpp"

namespace naxtv::gc::ws {

namespace {

class GcSourceEventSink final : public EventSink {
public:
	GcSourceEventSink(std::string source_name, naxtv::ws::VendorHost *vendor_host)
		: source_name_(std::move(source_name)),
		  vendor_host_(vendor_host)
	{
	}

	void set_source_name(std::string new_name)
	{
		std::lock_guard<std::mutex> lock(name_mutex_);
		source_name_ = std::move(new_name);
	}

	void on_engine_event(const EngineEvent &event) override
	{
		if (!vendor_host_) {
			return;
		}
		std::string name_copy;
		{
			std::lock_guard<std::mutex> lock(name_mutex_);
			name_copy = source_name_;
		}
		// Defer JSON serialization to the shared VendorHost relay thread
		vendor_host_->emit_event_deferred([name = std::move(name_copy), ev = event]() {
			SerializedWsEvent serialized = serialize_engine_event(name, ev);
			return naxtv::ws::VendorHost::DeferredEvent{std::move(serialized.event_type),
								    std::move(serialized.data)};
		});
	}

private:
	mutable std::mutex name_mutex_;
	std::string source_name_;
	naxtv::ws::VendorHost *vendor_host_{nullptr};
};

} // namespace

class GcWsBridge::RegistryWatcher final : public SourceRegistryListener {
public:
	explicit RegistryWatcher(naxtv::ws::VendorHost *vendor_host) : vendor_host_(vendor_host) {}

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
		std::shared_ptr<GcSourceEventSink> sink;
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
		std::shared_ptr<GcSourceEventSink> sink;
	};

	void attach_record(const std::shared_ptr<SourceRecord> &rec)
	{
		if (!rec || !rec->engine || !vendor_host_) {
			return;
		}
		auto sink = std::make_shared<GcSourceEventSink>(rec->get_name(), vendor_host_);
		{
			std::lock_guard<std::mutex> lock(mutex_);
			if (sinks_.find(rec->instance_id) != sinks_.end()) {
				return;
			}
			sinks_.emplace(rec->instance_id, AttachedSink{rec->engine, sink});
		}
		rec->engine->subscribe(sink.get());
	}

	naxtv::ws::VendorHost *vendor_host_{nullptr};
	std::mutex mutex_;
	std::unordered_map<uint64_t, AttachedSink> sinks_;
};

std::vector<WsSourceInfo> ObsWsSourceHost::list_sources() const
{
	const auto records = SourceRegistry::instance().list_sources();
	std::vector<WsSourceInfo> out;
	out.reserve(records.size());
	for (const auto &rec : records) {
		if (!rec) {
			continue;
		}
		out.push_back(WsSourceInfo{rec->instance_id, rec->get_name(), rec->engine});
	}
	return out;
}

std::optional<WsSourceInfo> ObsWsSourceHost::find_source_by_name(std::string_view name) const
{
	const auto rec = SourceRegistry::instance().find_by_name(name);
	if (!rec) {
		return std::nullopt;
	}
	return WsSourceInfo{rec->instance_id, rec->get_name(), rec->engine};
}

std::vector<WsTemplateInfo> ObsWsSourceHost::list_known_templates() const
{
	const auto entries = SourceRegistry::instance().list_known_templates();
	std::vector<WsTemplateInfo> out;
	out.reserve(entries.size());
	for (const auto &e : entries) {
		out.push_back(WsTemplateInfo{e.id, e.name, e.version});
	}
	return out;
}

Result<std::filesystem::path> ObsWsSourceHost::resolve_allowed_template_by_id(std::string_view id) const
{
	auto resolved = SourceRegistry::instance().resolve_allowed_template_by_id(id);
	if (!resolved.has_value()) {
		return Result<std::filesystem::path>::err(
			Error{"NXG-R020", "template id is not in the session allowlist"});
	}
	return Result<std::filesystem::path>::ok(std::move(*resolved));
}

Result<std::filesystem::path> ObsWsSourceHost::resolve_allowed_template_by_path(std::string_view raw_path) const
{
	auto resolved = SourceRegistry::instance().resolve_allowed_template_by_path(raw_path);
	if (!resolved.has_value()) {
		return Result<std::filesystem::path>::err(
			Error{"NXG-R020", "template path is not in the session allowlist"});
	}
	return Result<std::filesystem::path>::ok(std::move(*resolved));
}

Result<void> ObsWsSourceHost::load_template_on_source(uint64_t instance_id, const std::filesystem::path &dir)
{
	const auto rec = SourceRegistry::instance().find_by_id(instance_id);
	if (!rec) {
		return Result<void>::err(Error{"NXG-R010", "NaxTV GC source is no longer available"});
	}
	return rec->request_load_template(dir);
}

GcWsBridge::GcWsBridge() = default;

GcWsBridge::~GcWsBridge() = default;

void GcWsBridge::start(naxtv::ws::VendorHost &vendor_host)
{
	if (started_) {
		return;
	}
	host_ = std::make_unique<ObsWsSourceHost>();
	dispatcher_ = std::make_unique<WsDispatcher>(*host_);
	watcher_ = std::make_unique<RegistryWatcher>(&vendor_host);

	WsDispatcher *dispatcher_ptr = dispatcher_.get();
	for (const char *req_name : kWsRequestNames) {
		vendor_host.register_request(req_name, [dispatcher_ptr, req_name](const nlohmann::json &data) {
			return dispatcher_ptr->handle_request(req_name, data);
		});
	}

	SourceRegistry::instance().subscribe(watcher_.get());
	watcher_->attach_existing_sources();
	started_ = true;
}

void GcWsBridge::stop(naxtv::ws::VendorHost &vendor_host)
{
	if (!started_) {
		return;
	}
	started_ = false;

	if (watcher_) {
		SourceRegistry::instance().unsubscribe(watcher_.get());
		watcher_->detach_all();
		watcher_.reset();
	}

	for (const char *req_name : kWsRequestNames) {
		vendor_host.unregister_request(req_name);
	}

	dispatcher_.reset();
	host_.reset();
}

} // namespace naxtv::gc::ws

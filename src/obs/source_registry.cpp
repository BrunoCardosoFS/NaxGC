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

#include "obs/source_registry.hpp"

#include <algorithm>
#include <utility>

namespace naxgc {

SourceRegistry &SourceRegistry::instance()
{
	static SourceRegistry reg;
	return reg;
}

std::shared_ptr<SourceRecord> SourceRegistry::register_source(obs_source_t *source, std::shared_ptr<Engine> engine,
							      std::string template_path)
{
	auto rec = std::make_shared<SourceRecord>();
	const char *raw_name = source ? obs_source_get_name(source) : nullptr;
	rec->name = raw_name ? raw_name : "";
	rec->template_path = std::move(template_path);
	rec->engine = std::move(engine);
	rec->weak_source = source ? obs_source_get_weak_source(source) : nullptr;

	std::vector<SourceRegistryListener *> listeners_copy;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		rec->instance_id = ++next_id_;
		records_.push_back(rec);
		listeners_copy = listeners_;
	}

	for (SourceRegistryListener *l : listeners_copy) {
		if (l) {
			l->on_source_added(rec->instance_id);
		}
	}
	return rec;
}

void SourceRegistry::unregister_source(uint64_t instance_id)
{
	std::vector<SourceRegistryListener *> listeners_copy;
	bool removed = false;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		auto it = std::remove_if(records_.begin(), records_.end(),
					 [instance_id](const std::shared_ptr<SourceRecord> &r) {
						 return r && r->instance_id == instance_id;
					 });
		if (it != records_.end()) {
			records_.erase(it, records_.end());
			removed = true;
			listeners_copy = listeners_;
		}
	}

	if (removed) {
		for (SourceRegistryListener *l : listeners_copy) {
			if (l) {
				l->on_source_removed(instance_id);
			}
		}
	}
}

void SourceRegistry::update_name(uint64_t instance_id, std::string new_name)
{
	std::shared_ptr<SourceRecord> rec;
	std::vector<SourceRegistryListener *> listeners_copy;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		for (const auto &r : records_) {
			if (r && r->instance_id == instance_id) {
				rec = r;
				break;
			}
		}
		if (!rec) {
			return;
		}
		listeners_copy = listeners_;
	}

	{
		std::lock_guard<std::mutex> rlock(rec->mutex);
		if (rec->name == new_name) {
			return;
		}
		rec->name = new_name;
	}

	for (SourceRegistryListener *l : listeners_copy) {
		if (l) {
			l->on_source_renamed(instance_id, new_name);
		}
	}
}

void SourceRegistry::update_template_path(uint64_t instance_id, std::string new_path)
{
	std::shared_ptr<SourceRecord> rec;
	std::vector<SourceRegistryListener *> listeners_copy;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		for (const auto &r : records_) {
			if (r && r->instance_id == instance_id) {
				rec = r;
				break;
			}
		}
		if (!rec) {
			return;
		}
		listeners_copy = listeners_;
	}

	{
		std::lock_guard<std::mutex> rlock(rec->mutex);
		if (rec->template_path == new_path) {
			return;
		}
		rec->template_path = new_path;
	}

	for (SourceRegistryListener *l : listeners_copy) {
		if (l) {
			l->on_source_template_path_changed(instance_id, new_path);
		}
	}
}

void SourceRegistry::update_diagnostics(uint64_t instance_id, std::vector<Diagnostic> errors,
					std::vector<Diagnostic> warnings)
{
	std::shared_ptr<SourceRecord> rec = find_by_id(instance_id);
	if (!rec) {
		return;
	}
	std::lock_guard<std::mutex> rlock(rec->mutex);
	rec->last_errors = std::move(errors);
	rec->last_warnings = std::move(warnings);
}

std::vector<std::shared_ptr<SourceRecord>> SourceRegistry::list_sources() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return records_;
}

std::shared_ptr<SourceRecord> SourceRegistry::find_by_id(uint64_t instance_id) const
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (const auto &r : records_) {
		if (r && r->instance_id == instance_id) {
			return r;
		}
	}
	return nullptr;
}

std::shared_ptr<SourceRecord> SourceRegistry::find_by_name(std::string_view name) const
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (const auto &r : records_) {
		if (r && r->get_name() == name) {
			return r;
		}
	}
	return nullptr;
}

void SourceRegistry::subscribe(SourceRegistryListener *listener)
{
	if (!listener) {
		return;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	if (std::find(listeners_.begin(), listeners_.end(), listener) == listeners_.end()) {
		listeners_.push_back(listener);
	}
}

void SourceRegistry::unsubscribe(SourceRegistryListener *listener)
{
	if (!listener) {
		return;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	listeners_.erase(std::remove(listeners_.begin(), listeners_.end(), listener), listeners_.end());
}

} // namespace naxgc

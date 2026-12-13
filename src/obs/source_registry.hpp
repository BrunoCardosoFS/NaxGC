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

#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <obs.h>

#include "core/engine/engine.hpp"
#include "core/util/result.hpp"

namespace naxgc {

struct SourceRecord {
	uint64_t instance_id{0};
	std::string name;
	std::string template_path;
	std::shared_ptr<Engine> engine;
	obs_weak_source_t *weak_source{nullptr};
	std::vector<Diagnostic> last_errors;
	std::vector<Diagnostic> last_warnings;
	mutable std::mutex mutex;

	~SourceRecord()
	{
		if (weak_source) {
			obs_weak_source_release(weak_source);
			weak_source = nullptr;
		}
	}

	SourceRecord() = default;
	SourceRecord(const SourceRecord &) = delete;
	SourceRecord &operator=(const SourceRecord &) = delete;

	obs_source_t *acquire_source() const { return weak_source ? obs_weak_source_get_source(weak_source) : nullptr; }

	std::string get_name() const
	{
		std::lock_guard<std::mutex> lock(mutex);
		return name;
	}

	std::string get_template_path() const
	{
		std::lock_guard<std::mutex> lock(mutex);
		return template_path;
	}

	std::vector<Diagnostic> get_errors() const
	{
		std::lock_guard<std::mutex> lock(mutex);
		return last_errors;
	}

	std::vector<Diagnostic> get_warnings() const
	{
		std::lock_guard<std::mutex> lock(mutex);
		return last_warnings;
	}
};

class SourceRegistryListener {
public:
	virtual ~SourceRegistryListener() = default;
	virtual void on_source_added(uint64_t instance_id) = 0;
	virtual void on_source_removed(uint64_t instance_id) = 0;
	virtual void on_source_renamed(uint64_t instance_id, const std::string &new_name) = 0;
	virtual void on_source_template_path_changed(uint64_t instance_id, const std::string &new_path) = 0;
};

class SourceRegistry {
public:
	static SourceRegistry &instance();

	std::shared_ptr<SourceRecord> register_source(obs_source_t *source, std::shared_ptr<Engine> engine,
						      std::string template_path);
	void unregister_source(uint64_t instance_id);

	void update_name(uint64_t instance_id, std::string new_name);
	void update_template_path(uint64_t instance_id, std::string new_path);
	void update_diagnostics(uint64_t instance_id, std::vector<Diagnostic> errors, std::vector<Diagnostic> warnings);

	std::vector<std::shared_ptr<SourceRecord>> list_sources() const;
	std::shared_ptr<SourceRecord> find_by_id(uint64_t instance_id) const;
	std::shared_ptr<SourceRecord> find_by_name(std::string_view name) const;

	void subscribe(SourceRegistryListener *listener);
	void unsubscribe(SourceRegistryListener *listener);

private:
	SourceRegistry() = default;

	mutable std::mutex mutex_;
	uint64_t next_id_{0};
	std::vector<std::shared_ptr<SourceRecord>> records_;
	std::vector<SourceRegistryListener *> listeners_;
};

} // namespace naxgc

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
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <obs.h>

#include "modules/gc/core/engine/engine.hpp"
#include "common/util/result.hpp"

namespace naxtv::gc {

struct KnownTemplateEntry {
	std::string id;
	std::string name;
	std::string version;
	std::filesystem::path canonical_dir;
};

struct SourceRecord {
	uint64_t instance_id{0};
	std::string name;
	std::string template_path;
	std::shared_ptr<Engine> engine;
	obs_weak_source_t *weak_source{nullptr};
	std::vector<Diagnostic> last_errors;
	std::vector<Diagnostic> last_warnings;
	std::function<Result<void>(const std::filesystem::path &)> load_template_fn;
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

	void set_load_template_handler(std::function<Result<void>(const std::filesystem::path &)> fn)
	{
		std::lock_guard<std::mutex> lock(mutex);
		load_template_fn = std::move(fn);
	}

	Result<void> request_load_template(const std::filesystem::path &dir) const
	{
		std::function<Result<void>(const std::filesystem::path &)> fn;
		{
			std::lock_guard<std::mutex> lock(mutex);
			fn = load_template_fn;
		}
		if (!fn) {
			return Result<void>::err(Error{"NXG-R010", "NaxTV GC source is no longer available"});
		}
		return fn(dir);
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

	void remember_template_path(const std::filesystem::path &dir);
	void remember_loaded_template(const std::filesystem::path &dir, std::string id, std::string name,
				      std::string version);
	std::vector<KnownTemplateEntry> list_known_templates() const;
	std::optional<std::filesystem::path> resolve_allowed_template_by_id(std::string_view id) const;
	std::optional<std::filesystem::path> resolve_allowed_template_by_path(std::string_view raw_path) const;

	void subscribe(SourceRegistryListener *listener);
	void unsubscribe(SourceRegistryListener *listener);

private:
	SourceRegistry() = default;

	mutable std::mutex mutex_;
	uint64_t next_id_{0};
	std::vector<std::shared_ptr<SourceRecord>> records_;
	std::vector<KnownTemplateEntry> known_templates_;
	std::vector<SourceRegistryListener *> listeners_;
};

} // namespace naxtv::gc

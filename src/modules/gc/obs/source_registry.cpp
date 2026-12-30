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

#include "modules/gc/obs/source_registry.hpp"

#include <algorithm>
#include <system_error>
#include <utility>

namespace naxtv::gc {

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

void SourceRegistry::remember_template_path(const std::filesystem::path &dir)
{
	if (dir.empty()) {
		return;
	}
	std::error_code ec;
	const std::filesystem::path canon = std::filesystem::canonical(dir, ec);
	if (ec || !std::filesystem::is_directory(canon, ec) || ec) {
		return;
	}

	std::lock_guard<std::mutex> lock(mutex_);
	for (const auto &entry : known_templates_) {
		std::error_code eq_ec;
		if (std::filesystem::equivalent(entry.canonical_dir, canon, eq_ec) && !eq_ec) {
			return;
		}
	}
	known_templates_.push_back(KnownTemplateEntry{"", "", "", canon});
}

void SourceRegistry::remember_loaded_template(const std::filesystem::path &dir, std::string id, std::string name,
					      std::string version)
{
	if (dir.empty()) {
		return;
	}
	std::error_code ec;
	const std::filesystem::path canon = std::filesystem::canonical(dir, ec);
	if (ec || !std::filesystem::is_directory(canon, ec) || ec) {
		return;
	}

	std::lock_guard<std::mutex> lock(mutex_);
	for (auto it = known_templates_.begin(); it != known_templates_.end(); ++it) {
		std::error_code eq_ec;
		if (std::filesystem::equivalent(it->canonical_dir, canon, eq_ec) && !eq_ec) {
			KnownTemplateEntry updated = *it;
			updated.id = std::move(id);
			updated.name = std::move(name);
			updated.version = std::move(version);
			updated.canonical_dir = canon;
			// Move to back so resolve_allowed_template_by_id prefers the most recently loaded path
			known_templates_.erase(it);
			known_templates_.push_back(std::move(updated));
			return;
		}
	}
	known_templates_.push_back(KnownTemplateEntry{std::move(id), std::move(name), std::move(version), canon});
}

std::vector<KnownTemplateEntry> SourceRegistry::list_known_templates() const
{
	std::vector<KnownTemplateEntry> result;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		// Deduplicate by id from back to front (preferring most recently loaded entry)
		for (auto it = known_templates_.rbegin(); it != known_templates_.rend(); ++it) {
			if (it->id.empty()) {
				continue;
			}
			const bool already_added =
				std::any_of(result.begin(), result.end(),
					    [&](const KnownTemplateEntry &e) { return e.id == it->id; });
			if (!already_added) {
				result.push_back(*it);
			}
		}
	}
	std::sort(result.begin(), result.end(), [](const KnownTemplateEntry &a, const KnownTemplateEntry &b) {
		if (a.name != b.name) {
			return a.name < b.name;
		}
		return a.id < b.id;
	});
	return result;
}

std::optional<std::filesystem::path> SourceRegistry::resolve_allowed_template_by_id(std::string_view id) const
{
	if (id.empty()) {
		return std::nullopt;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto it = known_templates_.rbegin(); it != known_templates_.rend(); ++it) {
		if (it->id == id) {
			std::error_code ec;
			if (std::filesystem::is_directory(it->canonical_dir, ec) && !ec) {
				return it->canonical_dir;
			}
		}
	}
	return std::nullopt;
}

std::optional<std::filesystem::path> SourceRegistry::resolve_allowed_template_by_path(std::string_view raw_path) const
{
	if (raw_path.empty()) {
		return std::nullopt;
	}
	std::error_code ec;
	const std::filesystem::path requested = std::filesystem::u8path(raw_path.begin(), raw_path.end());
	const std::filesystem::path canon = std::filesystem::canonical(requested, ec);
	if (ec || !std::filesystem::is_directory(canon, ec) || ec) {
		return std::nullopt;
	}

	std::lock_guard<std::mutex> lock(mutex_);
	for (auto it = known_templates_.rbegin(); it != known_templates_.rend(); ++it) {
		std::error_code eq_ec;
		if (std::filesystem::equivalent(it->canonical_dir, canon, eq_ec) && !eq_ec) {
			return it->canonical_dir;
		}
	}
	return std::nullopt;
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

} // namespace naxtv::gc

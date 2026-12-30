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

#include "modules/gc/ws/ws_protocol.hpp"

namespace naxtv::ws {
class VendorHost;
}

namespace naxtv::gc::ws {

/**
 * SourceHost implementation backed by the GC OBS SourceRegistry.
 */
class ObsWsSourceHost final : public WsSourceHost {
public:
	std::vector<WsSourceInfo> list_sources() const override;
	std::optional<WsSourceInfo> find_source_by_name(std::string_view name) const override;

	std::vector<WsTemplateInfo> list_known_templates() const override;
	Result<std::filesystem::path> resolve_allowed_template_by_id(std::string_view id) const override;
	Result<std::filesystem::path> resolve_allowed_template_by_path(std::string_view raw_path) const override;
	Result<void> load_template_on_source(uint64_t instance_id, const std::filesystem::path &dir) override;
};

/**
 * Bridges the GC module's pure WsDispatcher and SourceRegistry events
 * onto the shared platform naxtv::ws::VendorHost.
 */
class GcWsBridge {
public:
	GcWsBridge();
	~GcWsBridge();

	GcWsBridge(const GcWsBridge &) = delete;
	GcWsBridge &operator=(const GcWsBridge &) = delete;

	void start(naxtv::ws::VendorHost &vendor_host);
	void stop(naxtv::ws::VendorHost &vendor_host);

private:
	class RegistryWatcher;

	std::unique_ptr<ObsWsSourceHost> host_;
	std::unique_ptr<WsDispatcher> dispatcher_;
	std::unique_ptr<RegistryWatcher> watcher_;
	bool started_{false};
};

} // namespace naxtv::gc::ws

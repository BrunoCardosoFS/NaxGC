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

#include "ws/requests.hpp"

#include <array>
#include <exception>

#include <obs-module.h>

#include "obs/source_registry.hpp"
#include "ws/obs_data_json.hpp"

namespace naxgc::ws {

namespace {

struct RequestBinding {
	const char *request_type{nullptr};
	WsDispatcher *dispatcher{nullptr};
};

std::array<RequestBinding, kWsRequestNames.size()> g_bindings;

void on_vendor_request(obs_data_t *request_data, obs_data_t *response_data, void *priv_data)
{
	if (!response_data) {
		return;
	}

	try {
		const auto *binding = static_cast<const RequestBinding *>(priv_data);
		if (!binding || !binding->dispatcher || !binding->request_type) {
			json_to_obs_data(nlohmann::json{{"ok", false},
							{"error",
							 {{"code", "NXG-R999"},
							  {"message", "WebSocket dispatcher unavailable"}}}},
					 response_data);
			return;
		}

		const nlohmann::json req_json = obs_data_to_json(request_data);
		const nlohmann::json resp_json = binding->dispatcher->handle_request(binding->request_type, req_json);
		json_to_obs_data(resp_json, response_data);
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxGC] Exception handling obs-websocket request: %s", ex.what());
		json_to_obs_data(nlohmann::json{{"ok", false},
						{"error", {{"code", "NXG-R999"}, {"message", "internal error"}}}},
				 response_data);
	} catch (...) {
		blog(LOG_ERROR, "[NaxGC] Unknown exception handling obs-websocket request");
		json_to_obs_data(nlohmann::json{{"ok", false},
						{"error", {{"code", "NXG-R999"}, {"message", "internal error"}}}},
				 response_data);
	}
}

} // namespace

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
		return Result<void>::err(Error{"NXG-R010", "NaxGC source is no longer available"});
	}
	return rec->request_load_template(dir);
}

void register_ws_requests(obs_websocket_vendor vendor, WsDispatcher *dispatcher)
{
	if (!vendor || !dispatcher) {
		return;
	}
	for (std::size_t i = 0; i < kWsRequestNames.size(); ++i) {
		g_bindings[i] = RequestBinding{kWsRequestNames[i], dispatcher};
		if (!obs_websocket_vendor_register_request(vendor, kWsRequestNames[i], &on_vendor_request,
							   &g_bindings[i])) {
			blog(LOG_WARNING, "[NaxGC] Failed to register obs-websocket request '%s'", kWsRequestNames[i]);
		}
	}
}

void unregister_ws_requests(obs_websocket_vendor vendor)
{
	if (!vendor) {
		return;
	}
	for (std::size_t i = 0; i < kWsRequestNames.size(); ++i) {
		obs_websocket_vendor_unregister_request(vendor, kWsRequestNames[i]);
		g_bindings[i] = RequestBinding{};
	}
}

} // namespace naxgc::ws

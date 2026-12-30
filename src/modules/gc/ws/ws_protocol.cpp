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

#include "modules/gc/ws/ws_protocol.hpp"

#include <cmath>
#include <type_traits>
#include <utility>

namespace naxtv::gc::ws {

namespace {

nlohmann::json make_ok()
{
	return nlohmann::json{{"ok", true}};
}

nlohmann::json make_error(std::string_view code, std::string_view message)
{
	return nlohmann::json{
		{"ok", false},
		{"error", {{"code", code}, {"message", message}}},
	};
}

nlohmann::json make_error(const Error &err)
{
	return make_error(err.code, err.message);
}

const char *origin_to_string(ChangeOrigin origin) noexcept
{
	switch (origin) {
	case ChangeOrigin::Ui:
		return "ui";
	case ChangeOrigin::WebSocket:
		return "ws";
	case ChangeOrigin::Action:
		return "action";
	case ChangeOrigin::State:
		return "state";
	case ChangeOrigin::Hotkey:
		return "hotkey";
	case ChangeOrigin::System:
		return "system";
	}
	return "system";
}

nlohmann::json property_value_to_json(const PropertyValue &val)
{
	return std::visit(
		[](const auto &v) -> nlohmann::json {
			using T = std::decay_t<decltype(v)>;
			if constexpr (std::is_same_v<T, Color>) {
				return v.to_hex_string();
			} else {
				return v;
			}
		},
		val);
}

nlohmann::json diagnostics_to_json_array(const std::vector<Diagnostic> &diags)
{
	nlohmann::json arr = nlohmann::json::array();
	for (const auto &d : diags) {
		nlohmann::json item{
			{"code", d.code},
			{"path", d.json_path},
			{"message", d.message},
		};
		if (d.line.has_value()) {
			item["line"] = *d.line;
		}
		if (d.column.has_value()) {
			item["column"] = *d.column;
		}
		arr.push_back(std::move(item));
	}
	return arr;
}

Result<PropertyValue> json_to_property_value(const nlohmann::json &jv)
{
	if (jv.is_boolean()) {
		return Result<PropertyValue>::ok(jv.get<bool>());
	}
	if (jv.is_number()) {
		const double d = jv.get<double>();
		if (!std::isfinite(d)) {
			return Result<PropertyValue>::err(Error{"NXG-R002", "expected finite number value"});
		}
		return Result<PropertyValue>::ok(d);
	}
	if (jv.is_string()) {
		return Result<PropertyValue>::ok(jv.get<std::string>());
	}
	return Result<PropertyValue>::err(Error{"NXG-R002", "value must be a boolean, number, or string"});
}

Result<ControlKeyValue> parse_item_object(const nlohmann::json &item)
{
	if (!item.is_object()) {
		return Result<ControlKeyValue>::err(Error{"NXG-R002", "each item must be an object"});
	}

	const bool has_key = item.contains("key");
	const bool has_path = item.contains("path");
	if (has_key == has_path) {
		return Result<ControlKeyValue>::err(
			Error{"NXG-R001", "item must specify exactly one of 'key' or 'path'"});
	}

	ControlKeyValue out;
	if (has_key) {
		if (!item["key"].is_string() || item["key"].get_ref<const std::string &>().empty()) {
			return Result<ControlKeyValue>::err(Error{"NXG-R001", "'key' must be a non-empty string"});
		}
		out.key_or_path = item["key"].get<std::string>();
		out.is_property_path = false;
	} else {
		if (!item["path"].is_string() || item["path"].get_ref<const std::string &>().empty()) {
			return Result<ControlKeyValue>::err(Error{"NXG-R001", "'path' must be a non-empty string"});
		}
		out.key_or_path = item["path"].get<std::string>();
		out.is_property_path = true;
	}

	if (!item.contains("value")) {
		return Result<ControlKeyValue>::err(Error{"NXG-R002", "missing required 'value' field"});
	}

	auto val_res = json_to_property_value(item["value"]);
	if (val_res.is_err()) {
		return Result<ControlKeyValue>::err(val_res.error());
	}
	out.value = std::move(val_res.value());
	return Result<ControlKeyValue>::ok(std::move(out));
}

nlohmann::json template_info_to_json(const TemplateInfo &info)
{
	return nlohmann::json{
		{"id", info.id},
		{"name", info.name},
		{"version", info.version},
	};
}

} // namespace

SerializedWsEvent serialize_engine_event(std::string_view source_name, const EngineEvent &event)
{
	return std::visit(
		[source_name](const auto &ev) -> SerializedWsEvent {
			using T = std::decay_t<decltype(ev)>;
			if constexpr (std::is_same_v<T, StateChangedEvent>) {
				nlohmann::json payload{
					{"source", source_name},
					{"value", property_value_to_json(ev.value)},
					{"origin", origin_to_string(ev.origin)},
				};
				if (!ev.key.empty()) {
					payload["key"] = ev.key;
				}
				if (!ev.path.empty()) {
					payload["path"] = ev.path;
				}
				return SerializedWsEvent{"gc.state_changed", std::move(payload)};
			} else if constexpr (std::is_same_v<T, ClipStartedEvent>) {
				nlohmann::json payload{
					{"source", source_name},
					{"clip", ev.clip},
				};
				if (ev.parent.has_value()) {
					payload["parent"] = *ev.parent;
				}
				return SerializedWsEvent{"gc.clip_started", std::move(payload)};
			} else if constexpr (std::is_same_v<T, ClipFinishedEvent>) {
				const char *reason = (ev.reason == ClipFinishReason::Stopped) ? "stopped" : "end";
				return SerializedWsEvent{"gc.clip_finished", nlohmann::json{
										  {"source", source_name},
										  {"clip", ev.clip},
										  {"reason", reason},
									  }};
			} else if constexpr (std::is_same_v<T, TemplateLoadedEvent>) {
				return SerializedWsEvent{"gc.template_loaded",
							 nlohmann::json{
								 {"source", source_name},
								 {"id", ev.template_id},
								 {"name", ev.template_name},
								 {"warnings", diagnostics_to_json_array(ev.warnings)},
							 }};
			} else {
				return SerializedWsEvent{"gc.template_error",
							 nlohmann::json{
								 {"source", source_name},
								 {"errors", diagnostics_to_json_array(ev.errors)},
							 }};
			}
		},
		event);
}

Result<WsSourceInfo> WsDispatcher::resolve_source(const nlohmann::json &request_data) const
{
	if (!request_data.is_object() && !request_data.is_null()) {
		return Result<WsSourceInfo>::err(Error{"NXG-R002", "requestData must be a JSON object"});
	}

	if (request_data.is_object() && request_data.contains("source")) {
		const auto &src_field = request_data["source"];
		if (!src_field.is_string()) {
			return Result<WsSourceInfo>::err(Error{"NXG-R010", "'source' must be a string"});
		}
		const std::string &name = src_field.get_ref<const std::string &>();
		if (!name.empty()) {
			auto found = host_.find_source_by_name(name);
			if (!found.has_value() || !found->engine) {
				return Result<WsSourceInfo>::err(
					Error{"NXG-R010", "NaxTV GC source '" + name + "' not found"});
			}
			return Result<WsSourceInfo>::ok(std::move(*found));
		}
	}

	auto sources = host_.list_sources();
	if (sources.empty()) {
		return Result<WsSourceInfo>::err(Error{"NXG-R010", "no NaxTV GC sources are currently active"});
	}
	if (sources.size() > 1) {
		return Result<WsSourceInfo>::err(
			Error{"NXG-R010", "multiple NaxTV GC sources are active; specify 'source'"});
	}
	if (!sources.front().engine) {
		return Result<WsSourceInfo>::err(Error{"NXG-R010", "NaxTV GC source engine is unavailable"});
	}
	return Result<WsSourceInfo>::ok(std::move(sources.front()));
}

nlohmann::json WsDispatcher::handle_request(std::string_view request_type, const nlohmann::json &request_data)
{
	if (!request_data.is_object() && !request_data.is_null()) {
		return make_error("NXG-R002", "requestData must be a JSON object");
	}

	if (request_type == "gc.get_state") {
		return handle_get_state(request_data);
	}
	if (request_type == "gc.set") {
		return handle_set(request_data);
	}
	if (request_type == "gc.set_many") {
		return handle_set_many(request_data);
	}
	if (request_type == "gc.take") {
		return handle_take(request_data);
	}
	if (request_type == "gc.action") {
		return handle_action(request_data);
	}
	if (request_type == "gc.play") {
		return handle_play(request_data);
	}
	if (request_type == "gc.stop") {
		return handle_stop(request_data);
	}
	if (request_type == "gc.apply_state") {
		return handle_apply_state(request_data);
	}
	if (request_type == "gc.load_template") {
		return handle_load_template(request_data);
	}
	if (request_type == "gc.reload_template") {
		return handle_reload_template(request_data);
	}
	if (request_type == "gc.reset_controls") {
		return handle_reset_controls(request_data);
	}
	if (request_type == "gc.list_sources") {
		return handle_list_sources();
	}
	if (request_type == "gc.list_templates") {
		return handle_list_templates();
	}

	return make_error("NXG-R003", "unknown request type");
}

nlohmann::json WsDispatcher::handle_get_state(const nlohmann::json &request_data) const
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	const TemplateInfo info = src.value().engine->template_info();
	const auto snap = src.value().engine->snapshot();

	nlohmann::json controls = nlohmann::json::object();
	nlohmann::json active_clips = nlohmann::json::array();

	if (snap && info.loaded) {
		for (const auto &[k, v] : snap->controls) {
			controls[k] = property_value_to_json(v);
		}
		for (const auto &clip_name : snap->active_clips) {
			active_clips.push_back(nlohmann::json{{"name", clip_name}});
		}
	}

	nlohmann::json resp = make_ok();
	resp["source"] = src.value().name;
	resp["loaded"] = info.loaded;
	if (info.loaded) {
		resp["template"] = template_info_to_json(info);
	}
	resp["controls"] = std::move(controls);
	resp["activeClips"] = std::move(active_clips);
	return resp;
}

nlohmann::json WsDispatcher::handle_set(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	auto parsed = parse_item_object(request_data);
	if (parsed.is_err()) {
		return make_error(parsed.error());
	}

	const auto &item = parsed.value();
	Result<void> res =
		item.is_property_path
			? src.value().engine->set_property(item.key_or_path, item.value, ChangeOrigin::WebSocket)
			: src.value().engine->set_control(item.key_or_path, item.value, ChangeOrigin::WebSocket);
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_set_many(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	if (!request_data.is_object() || !request_data.contains("items") || !request_data["items"].is_array() ||
	    request_data["items"].empty()) {
		return make_error("NXG-R002", "expected non-empty 'items' array");
	}

	std::vector<ControlKeyValue> items;
	items.reserve(request_data["items"].size());
	for (const auto &raw_item : request_data["items"]) {
		auto parsed = parse_item_object(raw_item);
		if (parsed.is_err()) {
			return make_error(parsed.error());
		}
		items.push_back(std::move(parsed.value()));
	}

	auto res = src.value().engine->set_many(items, ChangeOrigin::WebSocket);
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_take(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	if (!request_data.is_object() || !request_data.contains("action") || !request_data["action"].is_string() ||
	    request_data["action"].get_ref<const std::string &>().empty()) {
		return make_error("NXG-R003", "missing or invalid 'action' field");
	}
	const std::string &action_name = request_data["action"].get_ref<const std::string &>();

	std::vector<ControlKeyValue> items;
	if (request_data.contains("items")) {
		if (!request_data["items"].is_array()) {
			return make_error("NXG-R002", "'items' must be an array");
		}
		items.reserve(request_data["items"].size());
		for (const auto &raw_item : request_data["items"]) {
			auto parsed = parse_item_object(raw_item);
			if (parsed.is_err()) {
				return make_error(parsed.error());
			}
			items.push_back(std::move(parsed.value()));
		}
	}

	Result<void> res = items.empty() ? src.value().engine->run_action(action_name, ChangeOrigin::WebSocket)
					 : src.value().engine->take(items, action_name, ChangeOrigin::WebSocket);
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_action(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	if (!request_data.is_object() || !request_data.contains("name") || !request_data["name"].is_string() ||
	    request_data["name"].get_ref<const std::string &>().empty()) {
		return make_error("NXG-R003", "missing or invalid action 'name'");
	}

	auto res = src.value().engine->run_action(request_data["name"].get_ref<const std::string &>(),
						  ChangeOrigin::WebSocket);
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_play(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	if (!request_data.is_object() || !request_data.contains("clip") || !request_data["clip"].is_string() ||
	    request_data["clip"].get_ref<const std::string &>().empty()) {
		return make_error("NXG-R003", "missing or invalid 'clip' name");
	}

	auto res = src.value().engine->play(request_data["clip"].get_ref<const std::string &>());
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_stop(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	if (!request_data.is_object() || !request_data.contains("clip") || !request_data["clip"].is_string() ||
	    request_data["clip"].get_ref<const std::string &>().empty()) {
		return make_error("NXG-R003", "missing or invalid 'clip' name");
	}

	auto res = src.value().engine->stop(request_data["clip"].get_ref<const std::string &>());
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_apply_state(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	if (!request_data.is_object() || !request_data.contains("state") || !request_data["state"].is_string() ||
	    request_data["state"].get_ref<const std::string &>().empty()) {
		return make_error("NXG-R003", "missing or invalid 'state' name");
	}

	auto res = src.value().engine->apply_state(request_data["state"].get_ref<const std::string &>(),
						   ChangeOrigin::WebSocket);
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_load_template(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	if (!request_data.is_object()) {
		return make_error("NXG-R020", "specify either 'id' or 'path' from known session templates");
	}

	const bool has_id = request_data.contains("id");
	const bool has_path = request_data.contains("path");
	if (has_id == has_path) {
		return make_error("NXG-R020", "specify exactly one of 'id' or 'path'");
	}

	Result<std::filesystem::path> resolved = Result<std::filesystem::path>::err(Error{"NXG-R020", "not allowed"});
	if (has_id) {
		if (!request_data["id"].is_string() || request_data["id"].get_ref<const std::string &>().empty()) {
			return make_error("NXG-R020", "'id' must be a non-empty string");
		}
		resolved = host_.resolve_allowed_template_by_id(request_data["id"].get_ref<const std::string &>());
	} else {
		if (!request_data["path"].is_string() || request_data["path"].get_ref<const std::string &>().empty()) {
			return make_error("NXG-R020", "'path' must be a non-empty string");
		}
		resolved = host_.resolve_allowed_template_by_path(request_data["path"].get_ref<const std::string &>());
	}

	if (resolved.is_err()) {
		return make_error(resolved.error());
	}

	auto load_res = host_.load_template_on_source(src.value().instance_id, resolved.value());
	if (load_res.is_err()) {
		return make_error(load_res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_reload_template(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	auto res = src.value().engine->reload_template();
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_reset_controls(const nlohmann::json &request_data)
{
	auto src = resolve_source(request_data);
	if (src.is_err()) {
		return make_error(src.error());
	}

	auto res = src.value().engine->reset_controls(ChangeOrigin::WebSocket);
	if (res.is_err()) {
		return make_error(res.error());
	}
	return make_ok();
}

nlohmann::json WsDispatcher::handle_list_sources() const
{
	nlohmann::json arr = nlohmann::json::array();
	for (const auto &src : host_.list_sources()) {
		nlohmann::json item{
			{"name", src.name},
			{"loaded", false},
		};
		if (src.engine) {
			const TemplateInfo info = src.engine->template_info();
			item["loaded"] = info.loaded;
			if (info.loaded) {
				item["template"] = template_info_to_json(info);
			}
		}
		arr.push_back(std::move(item));
	}

	nlohmann::json resp = make_ok();
	resp["sources"] = std::move(arr);
	return resp;
}

nlohmann::json WsDispatcher::handle_list_templates() const
{
	nlohmann::json arr = nlohmann::json::array();
	for (const auto &tpl : host_.list_known_templates()) {
		arr.push_back(nlohmann::json{
			{"id", tpl.id},
			{"name", tpl.name},
			{"version", tpl.version},
		});
	}

	nlohmann::json resp = make_ok();
	resp["templates"] = std::move(arr);
	return resp;
}

} // namespace naxtv::gc::ws

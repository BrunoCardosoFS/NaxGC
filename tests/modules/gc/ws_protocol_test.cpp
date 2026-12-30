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

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "modules/gc/core/engine/engine.hpp"
#include "modules/gc/ws/ws_protocol.hpp"

using namespace naxtv;
using namespace naxtv::gc;
using namespace naxtv::gc::ws;

namespace {

std::filesystem::path repo_template_dir()
{
	return std::filesystem::path(NAXTV_SOURCE_DIR) / "tests" / "modules" / "gc" / "fixtures" / "templates" / "classic_lower_third";
}

std::filesystem::path valid_fixtures_dir()
{
	return std::filesystem::path(NAXTV_SOURCE_DIR) / "tests" / "modules" / "gc" / "fixtures" / "manifests";
}

struct TempDirGuard {
	std::filesystem::path path;

	explicit TempDirGuard(std::string_view prefix)
	{
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		path = std::filesystem::temp_directory_path() / (std::string(prefix) + "_" + std::to_string(stamp));
		std::filesystem::create_directories(path);
	}

	~TempDirGuard()
	{
		std::error_code ec;
		std::filesystem::remove_all(path, ec);
	}
};

/**
 * Verifies that a JSON value uses only obs_data_t-compatible structures:
 * no null values and no arrays containing non-object elements.
 */
void assert_obs_data_compatible(const nlohmann::json &j)
{
	INFO("Inspecting JSON payload: " << j.dump());
	CHECK(!j.is_null());
	if (j.is_object()) {
		for (auto it = j.begin(); it != j.end(); ++it) {
			assert_obs_data_compatible(it.value());
		}
	} else if (j.is_array()) {
		for (const auto &elem : j) {
			CHECK(elem.is_object());
			assert_obs_data_compatible(elem);
		}
	}
}

class RecordingSink final : public EventSink {
public:
	void on_engine_event(const EngineEvent &event) override { events.push_back(event); }

	std::vector<EngineEvent> events;
};

struct AllowedTemplate {
	WsTemplateInfo info;
	std::filesystem::path canonical_dir;
};

class FakeWsSourceHost final : public WsSourceHost {
public:
	uint64_t add_source(std::string name, std::shared_ptr<Engine> engine)
	{
		const uint64_t id = ++next_id_;
		sources_.push_back(WsSourceInfo{id, std::move(name), std::move(engine)});
		return id;
	}

	void allow_template(const std::filesystem::path &dir, std::string id, std::string name, std::string version)
	{
		std::error_code ec;
		const auto canon = std::filesystem::canonical(dir, ec);
		REQUIRE(!ec);
		allowed_.push_back(
			AllowedTemplate{WsTemplateInfo{std::move(id), std::move(name), std::move(version)}, canon});
	}

	std::vector<WsSourceInfo> list_sources() const override { return sources_; }

	std::optional<WsSourceInfo> find_source_by_name(std::string_view name) const override
	{
		for (const auto &s : sources_) {
			if (s.name == name) {
				return s;
			}
		}
		return std::nullopt;
	}

	std::vector<WsTemplateInfo> list_known_templates() const override
	{
		std::vector<WsTemplateInfo> out;
		for (const auto &t : allowed_) {
			if (!t.info.id.empty()) {
				out.push_back(t.info);
			}
		}
		return out;
	}

	Result<std::filesystem::path> resolve_allowed_template_by_id(std::string_view id) const override
	{
		for (auto it = allowed_.rbegin(); it != allowed_.rend(); ++it) {
			if (it->info.id == id) {
				return Result<std::filesystem::path>::ok(it->canonical_dir);
			}
		}
		return Result<std::filesystem::path>::err(Error{"NXG-R020", "template id is not allowed"});
	}

	Result<std::filesystem::path> resolve_allowed_template_by_path(std::string_view raw_path) const override
	{
		std::error_code ec;
		const auto req = std::filesystem::u8path(raw_path.begin(), raw_path.end());
		const auto canon = std::filesystem::canonical(req, ec);
		if (ec) {
			return Result<std::filesystem::path>::err(Error{"NXG-R020", "template path is not allowed"});
		}
		for (const auto &t : allowed_) {
			std::error_code eq_ec;
			if (std::filesystem::equivalent(t.canonical_dir, canon, eq_ec) && !eq_ec) {
				return Result<std::filesystem::path>::ok(t.canonical_dir);
			}
		}
		return Result<std::filesystem::path>::err(Error{"NXG-R020", "template path is not allowed"});
	}

	Result<void> load_template_on_source(uint64_t instance_id, const std::filesystem::path &dir) override
	{
		for (const auto &s : sources_) {
			if (s.instance_id == instance_id && s.engine) {
				return s.engine->load_template(dir);
			}
		}
		return Result<void>::err(Error{"NXG-R010", "source not found"});
	}

private:
	uint64_t next_id_{0};
	std::vector<WsSourceInfo> sources_;
	std::vector<AllowedTemplate> allowed_;
};

nlohmann::json call_checked(WsDispatcher &disp, std::string_view req, const nlohmann::json &data)
{
	nlohmann::json resp = disp.handle_request(req, data);
	assert_obs_data_compatible(resp);
	return resp;
}

} // namespace

TEST_CASE("WsDispatcher source resolution handles 0, 1, and multiple sources")
{
	FakeWsSourceHost host;
	WsDispatcher disp(host);

	// 0 sources -> NXG-R010
	{
		auto resp = call_checked(disp, "gc.get_state", nlohmann::json::object());
		CHECK(resp["ok"] == false);
		CHECK(resp["error"]["code"] == "NXG-R010");
	}

	auto e1 = std::make_shared<Engine>();
	host.add_source("GC Principal", e1);

	// 1 source -> implicit selection succeeds (unloaded)
	{
		auto resp = call_checked(disp, "gc.get_state", nlohmann::json::object());
		CHECK(resp["ok"] == true);
		CHECK(resp["source"] == "GC Principal");
		CHECK(resp["loaded"] == false);
		CHECK(!resp.contains("template"));
		CHECK(resp["controls"].empty());
		CHECK(resp["activeClips"].empty());
	}

	// Non-string source -> NXG-R010
	{
		auto resp = call_checked(disp, "gc.get_state", nlohmann::json{{"source", 123}});
		CHECK(resp["ok"] == false);
		CHECK(resp["error"]["code"] == "NXG-R010");
	}

	// Set without template -> NXG-R004
	{
		auto resp = call_checked(disp, "gc.set", nlohmann::json{{"key", "linha1"}, {"value", "Maria"}});
		CHECK(resp["ok"] == false);
		CHECK(resp["error"]["code"] == "NXG-R004");
	}

	auto e2 = std::make_shared<Engine>();
	host.add_source("GC Secundario", e2);

	// >1 sources without explicit source -> NXG-R010
	{
		auto resp = call_checked(disp, "gc.get_state", nlohmann::json::object());
		CHECK(resp["ok"] == false);
		CHECK(resp["error"]["code"] == "NXG-R010");
	}

	// Non-existent source -> NXG-R010
	{
		auto resp = call_checked(disp, "gc.get_state", nlohmann::json{{"source", "Inexistente"}});
		CHECK(resp["ok"] == false);
		CHECK(resp["error"]["code"] == "NXG-R010");
	}

	// Explicit source -> succeeds
	{
		auto resp = call_checked(disp, "gc.get_state", nlohmann::json{{"source", "GC Secundario"}});
		CHECK(resp["ok"] == true);
		CHECK(resp["source"] == "GC Secundario");
	}
}

TEST_CASE("WsDispatcher executes full control, take, animation, state, and query flow")
{
	FakeWsSourceHost host;
	WsDispatcher disp(host);

	auto engine = std::make_shared<Engine>();
	RecordingSink sink;
	engine->subscribe(&sink);
	REQUIRE(engine->load_template(repo_template_dir()).is_ok());
	engine->wait_for_pending_loads();
	engine->tick(1.0f / 60.0f);

	host.add_source("NaxTV GC Lower Third", engine);
	host.allow_template(repo_template_dir(), "naxtv.gc.test.classic-lower-third", "Lower Third Jornal", "0.1.0");

	// list_sources & list_templates (never leak host filesystem paths)
	{
		auto sources_resp = call_checked(disp, "gc.list_sources", nlohmann::json::object());
		CHECK(sources_resp["ok"] == true);
		REQUIRE(sources_resp["sources"].size() == 1);
		CHECK(sources_resp["sources"][0]["name"] == "NaxTV GC Lower Third");
		CHECK(sources_resp["sources"][0]["loaded"] == true);
		CHECK(sources_resp["sources"][0]["template"]["id"] == "naxtv.gc.test.classic-lower-third");
		CHECK(!sources_resp["sources"][0].contains("path"));

		auto tpls_resp = call_checked(disp, "gc.list_templates", nlohmann::json::object());
		CHECK(tpls_resp["ok"] == true);
		REQUIRE(tpls_resp["templates"].size() == 1);
		CHECK(tpls_resp["templates"][0]["id"] == "naxtv.gc.test.classic-lower-third");
		CHECK(tpls_resp["templates"][0]["name"] == "Lower Third Jornal");
		CHECK(tpls_resp["templates"][0]["version"] == "0.1.0");
		CHECK(!tpls_resp["templates"][0].contains("path"));
	}

	// Invalid set payloads
	CHECK(call_checked(disp, "gc.set", nlohmann::json{{"value", "X"}})["error"]["code"] == "NXG-R001");
	CHECK(call_checked(disp, "gc.set",
			   nlohmann::json{{"key", "linha1"},
					  {"path", "layers.linha1texto.text"},
					  {"value", "X"}})["error"]["code"] == "NXG-R001");
	CHECK(call_checked(disp, "gc.set", nlohmann::json{{"key", "nao_existe"}, {"value", "X"}})["error"]["code"] ==
	      "NXG-R001");
	CHECK(call_checked(disp, "gc.set", nlohmann::json{{"key", "aovivo"}, {"value", "not-bool"}})["error"]["code"] ==
	      "NXG-R002");

	// set by key (incl. color coercion)
	sink.events.clear();
	CHECK(call_checked(disp, "gc.set", nlohmann::json{{"key", "cor_borda"}, {"value", "#112233"}})["ok"] == true);
	engine->tick(1.0f / 60.0f);
	auto st_after_color = call_checked(disp, "gc.get_state", nlohmann::json::object());
	CHECK(st_after_color["controls"]["cor_borda"] == "#112233");

	// set by path syncs control and emits StateChangedEvent with key + origin: ws
	sink.events.clear();
	CHECK(call_checked(disp, "gc.set",
			   nlohmann::json{{"path", "layers.linha1texto.text"}, {"value", "Maria Souza"}})["ok"] ==
	      true);
	engine->tick(1.0f / 60.0f);
	auto st_after_path = call_checked(disp, "gc.get_state", nlohmann::json::object());
	CHECK(st_after_path["controls"]["linha1"] == "Maria Souza");

	bool saw_ws_sync_event = false;
	for (const auto &ev : sink.events) {
		const SerializedWsEvent ser = serialize_engine_event("NaxTV GC Lower Third", ev);
		assert_obs_data_compatible(ser.data);
		if (ser.event_type == "gc.state_changed" && ser.data.value("key", "") == "linha1") {
			CHECK(ser.data["path"] == "layers.linha1texto.text");
			CHECK(ser.data["value"] == "Maria Souza");
			CHECK(ser.data["origin"] == "ws");
			saw_ws_sync_event = true;
		}
	}
	CHECK(saw_ws_sync_event);

	// set_many atomic failure rollback
	{
		auto fail_resp = call_checked(disp, "gc.set_many",
					      nlohmann::json{{"items",
							      {{{"key", "linha1"}, {"value", "Should Rollback"}},
							       {{"key", "unknown"}, {"value", "Bad"}}}}});
		CHECK(fail_resp["ok"] == false);
		CHECK(fail_resp["error"]["code"] == "NXG-R001");
		engine->tick(1.0f / 60.0f);
		CHECK(call_checked(disp, "gc.get_state", nlohmann::json::object())["controls"]["linha1"] == "Maria Souza");
	}

	// set_many atomic success
	{
		auto ok_resp = call_checked(disp, "gc.set_many",
					    nlohmann::json{{"items",
							    {{{"key", "linha1"}, {"value", "Ana Lima"}},
							     {{"key", "aovivo"}, {"value", false}}}}});
		CHECK(ok_resp["ok"] == true);
		engine->tick(1.0f / 60.0f);
		auto st = call_checked(disp, "gc.get_state", nlohmann::json::object());
		CHECK(st["controls"]["linha1"] == "Ana Lima");
		CHECK(st["controls"]["aovivo"] == false);
	}

	// take atomic rollback on invalid action
	{
		auto bad_take = call_checked(disp, "gc.take",
					     nlohmann::json{{"items", {{{"key", "linha1"}, {"value", "Aborted"}}}},
							    {"action", "missing_action"}});
		CHECK(bad_take["ok"] == false);
		CHECK(bad_take["error"]["code"] == "NXG-R003");
		engine->tick(1.0f / 60.0f);
		CHECK(call_checked(disp, "gc.get_state", nlohmann::json::object())["controls"]["linha1"] == "Ana Lima");
	}

	// take applies items + action on the exact same first animated tick
	{
		sink.events.clear();
		auto take_ok = call_checked(disp, "gc.take",
					    nlohmann::json{{"items",
							    {{{"key", "linha1"}, {"value", "Joao Pedro"}},
							     {{"key", "linha2"}, {"value", "Apresentador"}}}},
							   {"action", "show"}});
		CHECK(take_ok["ok"] == true);
		engine->tick(1.0f / 60.0f);

		CHECK(std::get<std::string>(
			      engine->scene().get_property_effective("layers.linha1texto.text").value()) ==
		      "Joao Pedro");
		CHECK(std::get<std::string>(
			      engine->scene().get_property_effective("layers.linha2texto.text").value()) ==
		      "Apresentador");

		auto st = call_checked(disp, "gc.get_state", nlohmann::json::object());
		CHECK(st["controls"]["linha1"] == "Joao Pedro");
		CHECK(st["controls"]["linha2"] == "Apresentador");
		REQUIRE(!st["activeClips"].empty());
		CHECK(st["activeClips"][0].contains("name"));
	}

	// play / stop / apply_state / action / reload_template / reset_controls
	{
		CHECK(call_checked(disp, "gc.play", nlohmann::json{{"clip", "loop_vivo"}})["ok"] == true);
		engine->tick(1.0f / 60.0f);
		auto st_play = call_checked(disp, "gc.get_state", nlohmann::json::object());
		bool has_loop = false;
		for (const auto &c : st_play["activeClips"]) {
			if (c["name"] == "loop_vivo") {
				has_loop = true;
			}
		}
		CHECK(has_loop);

		CHECK(call_checked(disp, "gc.stop", nlohmann::json{{"clip", "loop_vivo"}})["ok"] == true);
		engine->tick(1.0f / 60.0f);

		CHECK(call_checked(disp, "gc.apply_state", nlohmann::json{{"state", "tema_vermelho"}})["ok"] == true);
		engine->tick(1.0f / 60.0f);
		CHECK(call_checked(disp, "gc.get_state", nlohmann::json::object())["controls"]["tema"] == "tema_vermelho");

		CHECK(call_checked(disp, "gc.action", nlohmann::json{{"name", "hide"}})["ok"] == true);
		CHECK(call_checked(disp, "gc.reset_controls", nlohmann::json::object())["ok"] == true);
		engine->tick(1.0f / 60.0f);
		auto st_reset = call_checked(disp, "gc.get_state", nlohmann::json::object());
		CHECK(st_reset["controls"]["linha1"] == "");
		CHECK(st_reset["controls"]["tema"] == "tema_azul");

		CHECK(call_checked(disp, "gc.reload_template", nlohmann::json::object())["ok"] == true);
		engine->wait_for_pending_loads();
		engine->tick(1.0f / 60.0f);
		CHECK(call_checked(disp, "gc.get_state", nlohmann::json::object())["loaded"] == true);
	}
}

TEST_CASE("WsDispatcher load_template enforces allowlist (NXG-R020) and serializes template events")
{
	TempDirGuard temp("naxtv_gc_ws_tpl");
	const std::filesystem::path tpl2_dir = temp.path / "minimal_tpl";
	const std::filesystem::path bad_tpl_dir = temp.path / "bad_tpl";
	const std::filesystem::path outside_dir = temp.path / "outside_tpl";
	std::filesystem::create_directories(tpl2_dir);
	std::filesystem::create_directories(bad_tpl_dir);
	std::filesystem::create_directories(outside_dir);

	std::filesystem::copy_file(valid_fixtures_dir() / "valid" / "minimal.json", tpl2_dir / "manifest.json");
	std::filesystem::copy_file(valid_fixtures_dir() / "valid" / "layout.svg", tpl2_dir / "layout.svg");

	std::filesystem::copy_file(valid_fixtures_dir() / "invalid" / "e005_missing_required.json",
				   bad_tpl_dir / "manifest.json");
	std::filesystem::copy_file(valid_fixtures_dir() / "valid" / "layout.svg", bad_tpl_dir / "layout.svg");

	std::filesystem::copy_file(valid_fixtures_dir() / "valid" / "minimal.json", outside_dir / "manifest.json");
	std::filesystem::copy_file(valid_fixtures_dir() / "valid" / "layout.svg", outside_dir / "layout.svg");

	FakeWsSourceHost host;
	WsDispatcher disp(host);

	auto engine = std::make_shared<Engine>();
	RecordingSink sink;
	engine->subscribe(&sink);
	REQUIRE(engine->load_template(repo_template_dir()).is_ok());
	engine->wait_for_pending_loads();
	engine->tick(1.0f / 60.0f);

	host.add_source("GC1", engine);
	host.allow_template(repo_template_dir(), "naxtv.gc.test.classic-lower-third", "Lower Third Jornal", "0.1.0");
	host.allow_template(tpl2_dir, "exemplo.minimo", "Mínimo", "");

	// Disallowed path -> NXG-R020 and never leaks host absolute path
	{
		const std::string outside_str = outside_dir.u8string();
		auto resp = call_checked(disp, "gc.load_template", nlohmann::json{{"path", outside_str}});
		CHECK(resp["ok"] == false);
		CHECK(resp["error"]["code"] == "NXG-R020");
		CHECK(resp["error"]["message"].get<std::string>().find("outside_tpl") == std::string::npos);
	}

	// Disallowed id -> NXG-R020
	{
		auto resp = call_checked(disp, "gc.load_template", nlohmann::json{{"id", "unknown.tpl"}});
		CHECK(resp["ok"] == false);
		CHECK(resp["error"]["code"] == "NXG-R020");
	}

	// Both id and path -> NXG-R020
	{
		auto resp = call_checked(disp, "gc.load_template",
					 nlohmann::json{{"id", "exemplo.minimo"}, {"path", tpl2_dir.u8string()}});
		CHECK(resp["ok"] == false);
		CHECK(resp["error"]["code"] == "NXG-R020");
	}

	// Allowed by id -> switches template and emits template_loaded
	{
		sink.events.clear();
		auto resp = call_checked(disp, "gc.load_template", nlohmann::json{{"id", "exemplo.minimo"}});
		CHECK(resp["ok"] == true);
		engine->wait_for_pending_loads();
		engine->tick(1.0f / 60.0f);

		auto st = call_checked(disp, "gc.get_state", nlohmann::json::object());
		CHECK(st["template"]["id"] == "exemplo.minimo");

		bool saw_loaded = false;
		for (const auto &ev : sink.events) {
			const auto ser = serialize_engine_event("GC1", ev);
			assert_obs_data_compatible(ser.data);
			if (ser.event_type == "gc.template_loaded") {
				CHECK(ser.data["id"] == "exemplo.minimo");
				CHECK(ser.data["warnings"].is_array());
				saw_loaded = true;
			}
		}
		CHECK(saw_loaded);
	}

	// Allowed by path back to default template
	{
		auto resp =
			call_checked(disp, "gc.load_template", nlohmann::json{{"path", repo_template_dir().u8string()}});
		CHECK(resp["ok"] == true);
		engine->wait_for_pending_loads();
		engine->tick(1.0f / 60.0f);
		CHECK(call_checked(disp, "gc.get_state", nlohmann::json::object())["template"]["id"] ==
		      "naxtv.gc.test.classic-lower-third");
	}

	// Allowed invalid template emits template_error
	{
		host.allow_template(bad_tpl_dir, "bad.tpl", "Bad", "0.1.0");
		sink.events.clear();
		auto resp = call_checked(disp, "gc.load_template", nlohmann::json{{"id", "bad.tpl"}});
		CHECK(resp["ok"] == true);
		engine->wait_for_pending_loads();
		engine->tick(1.0f / 60.0f);

		bool saw_err = false;
		for (const auto &ev : sink.events) {
			const auto ser = serialize_engine_event("GC1", ev);
			assert_obs_data_compatible(ser.data);
			if (ser.event_type == "gc.template_error") {
				CHECK(ser.data["source"] == "GC1");
				CHECK(!ser.data["errors"].empty());
				CHECK(ser.data["errors"][0].contains("code"));
				CHECK(ser.data["errors"][0].contains("path"));
				CHECK(ser.data["errors"][0].contains("message"));
				CHECK(ser.data["errors"][0].contains("line"));
				CHECK(ser.data["errors"][0].contains("column"));
				saw_err = true;
			}
		}
		CHECK(saw_err);
	}
}

TEST_CASE("serialize_engine_event handles all event variants compatibly with obs_data_t")
{
	{
		const auto ser =
			serialize_engine_event("GC", StateChangedEvent{"linha1", "layers.linha1texto.text",
								       std::string("Hi"), ChangeOrigin::WebSocket});
		assert_obs_data_compatible(ser.data);
		CHECK(ser.event_type == "gc.state_changed");
		CHECK(ser.data["key"] == "linha1");
		CHECK(ser.data["path"] == "layers.linha1texto.text");
		CHECK(ser.data["value"] == "Hi");
		CHECK(ser.data["origin"] == "ws");
	}
	{
		const auto ser = serialize_engine_event("GC", ClipStartedEvent{"linha1.in", std::string("main.in")});
		assert_obs_data_compatible(ser.data);
		CHECK(ser.event_type == "gc.clip_started");
		CHECK(ser.data["clip"] == "linha1.in");
		CHECK(ser.data["parent"] == "main.in");
	}
	{
		const auto ser = serialize_engine_event("GC", ClipStartedEvent{"main.in", std::nullopt});
		assert_obs_data_compatible(ser.data);
		CHECK(!ser.data.contains("parent"));
	}
	{
		const auto ser = serialize_engine_event("GC", ClipFinishedEvent{"main.in", ClipFinishReason::End});
		assert_obs_data_compatible(ser.data);
		CHECK(ser.event_type == "gc.clip_finished");
		CHECK(ser.data["reason"] == "end");
	}
	{
		const auto ser = serialize_engine_event(
			"GC", TemplateLoadedEvent{
				      "tpl.id",
				      "Tpl Name",
				      1,
				      {Diagnostic{DiagnosticSeverity::Warning, "NXG-W001", "meta", "warn", 12, 5}}});
		assert_obs_data_compatible(ser.data);
		CHECK(ser.event_type == "gc.template_loaded");
		CHECK(ser.data["warnings"].size() == 1);
		CHECK(ser.data["warnings"][0]["line"] == 12);
		CHECK(ser.data["warnings"][0]["column"] == 5);
	}
	{
		const auto ser = serialize_engine_event(
			"GC", TemplateErrorEvent{{Diagnostic{DiagnosticSeverity::Error, "NXG-E001", "$", "bad"}}});
		assert_obs_data_compatible(ser.data);
		CHECK(ser.event_type == "gc.template_error");
		CHECK(ser.data["errors"].size() == 1);
		CHECK_FALSE(ser.data["errors"][0].contains("line"));
		CHECK_FALSE(ser.data["errors"][0].contains("column"));
	}
}

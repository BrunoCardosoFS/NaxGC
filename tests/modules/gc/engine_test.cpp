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

#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "modules/gc/core/engine/command_queue.hpp"
#include "modules/gc/core/engine/control_persistence.hpp"
#include "modules/gc/core/engine/engine.hpp"

using namespace naxtv;
using namespace naxtv::gc;

namespace {

std::filesystem::path repo_template_dir()
{
	return std::filesystem::path(NAXTV_SOURCE_DIR) / "tests" / "modules" / "gc" / "fixtures" / "templates" / "classic_lower_third";
}

std::filesystem::path invalid_fixtures_dir()
{
	return std::filesystem::path(NAXTV_SOURCE_DIR) / "tests" / "modules" / "gc" / "fixtures" / "manifests" / "invalid";
}

class RecordingSink final : public EventSink {
public:
	void on_engine_event(const EngineEvent &event) override { events.push_back(event); }

	std::vector<EngineEvent> events;
};

} // namespace

TEST_CASE("CommandQueue preserves FIFO order and coalesces consecutive Set commands")
{
	CommandQueue q(4);

	CHECK(q.push(CmdSetControl{"linha1", std::string("A"), ChangeOrigin::Ui}).is_ok());
	CHECK(q.push(CmdSetControl{"linha1", std::string("AB"), ChangeOrigin::Ui}).is_ok());
	CHECK(q.push(CmdSetControl{"linha1", std::string("ABC"), ChangeOrigin::Ui}).is_ok());
	CHECK(q.size() == 1);

	CHECK(q.push(CmdRunAction{"show", ChangeOrigin::Ui}).is_ok());
	CHECK(q.push(CmdSetControl{"linha1", std::string("ABCD"), ChangeOrigin::Ui}).is_ok());
	CHECK(q.size() == 3); // Set("ABC"), RunAction("show"), Set("ABCD") — never reordered

	CHECK(q.push(CmdSetProperty{"layers.linha1.x", 10.0, ChangeOrigin::Ui}).is_ok());
	CHECK(q.push(CmdSetProperty{"layers.linha1.x", 20.0, ChangeOrigin::Ui}).is_ok());
	CHECK(q.size() == 4);

	// Queue is full now; non-coalescing command returns NXG-R005
	auto full_res = q.push(CmdRunAction{"hide", ChangeOrigin::Ui});
	CHECK(full_res.is_err());
	CHECK(full_res.error().code == "NXG-R005");

	auto drained = q.drain();
	REQUIRE(drained.size() == 4);
	CHECK(q.size() == 0);
	CHECK(std::get<CmdSetControl>(drained[0]).value == PropertyValue{std::string("ABC")});
	CHECK(std::get<CmdRunAction>(drained[1]).action_name == "show");
	CHECK(std::get<CmdSetControl>(drained[2]).value == PropertyValue{std::string("ABCD")});
	CHECK(std::get<CmdSetProperty>(drained[3]).value == PropertyValue{20.0});
}

TEST_CASE("CommandQueue multi-threaded producer stress")
{
	CommandQueue q(256);
	std::vector<std::thread> threads;
	for (int t = 0; t < 4; ++t) {
		threads.emplace_back([&q, t]() {
			for (int i = 0; i < 40; ++i) {
				q.push(CmdSetControl{"k" + std::to_string(t), static_cast<double>(i),
						     ChangeOrigin::Ui});
			}
		});
	}
	for (auto &th : threads) {
		th.join();
	}
	auto drained = q.drain();
	CHECK(!drained.empty());
	CHECK(drained.size() <= 160);
}

TEST_CASE("control_persistence JSON round-trip and malformed input resilience")
{
	PersistedControlsByTemplate input;
	input["tpl.one"]["txt"] = std::string("Maria Oliveira");
	input["tpl.one"]["num"] = 42.5;
	input["tpl.one"]["flag"] = true;
	input["tpl.one"]["col"] = Color{0xff, 0xd2, 0x3f, 0xff};
	input["tpl.two"]["theme"] = std::string("tema_vermelho");

	const std::string raw = serialize_persisted_controls_json(input);
	const PersistedControlsByTemplate out = deserialize_persisted_controls_json(raw);

	REQUIRE(out.count("tpl.one") == 1);
	CHECK(std::get<std::string>(out.at("tpl.one").at("txt")) == "Maria Oliveira");
	CHECK(std::get<double>(out.at("tpl.one").at("num")) == doctest::Approx(42.5));
	CHECK(std::get<bool>(out.at("tpl.one").at("flag")) == true);
	CHECK(std::get<std::string>(out.at("tpl.one").at("col")) == "#ffd23f");
	CHECK(std::get<std::string>(out.at("tpl.two").at("theme")) == "tema_vermelho");

	CHECK(deserialize_persisted_controls_json("{not valid json").empty());
	CHECK(deserialize_persisted_controls_json("[1,2,3]").empty());
}

TEST_CASE("Engine loads template/, applies initialization order, and supports controls & actions")
{
	Engine engine;
	RecordingSink sink;
	engine.subscribe(&sink);

	// Before template load, commands return NXG-R004
	auto no_tpl = engine.set_control("linha1", std::string("Test"));
	CHECK(no_tpl.is_err());
	CHECK(no_tpl.error().code == "NXG-R004");

	PersistedControlsByTemplate persisted;
	persisted["naxtv.gc.test.classic-lower-third"]["linha1"] = std::string("Saved Name");
	persisted["naxtv.gc.test.classic-lower-third"]["cor_borda"] = std::string("#112233");
	persisted["naxtv.gc.test.classic-lower-third"]["aovivo"] = 123.0; // invalid type -> discarded with warning

	CHECK(engine.load_template(repo_template_dir(), persisted).is_ok());
	engine.wait_for_pending_loads();
	engine.tick(1.0f / 60.0f);

	const auto info = engine.template_info();
	CHECK(info.loaded);
	CHECK(info.id == "naxtv.gc.test.classic-lower-third");

	const auto snap = engine.snapshot();
	REQUIRE(snap != nullptr);
	CHECK(snap->template_id == "naxtv.gc.test.classic-lower-third");

	// Initialization order checks:
	// 1. Persisted valid controls restored
	CHECK(std::get<std::string>(snap->controls.at("linha1")) == "Saved Name");
	CHECK(std::get<Color>(snap->controls.at("cor_borda")) == Color{0x11, 0x22, 0x33, 0xff});
	// 2. Panel defaults applied where persisted was missing/invalid
	CHECK(std::get<bool>(snap->controls.at("aovivo")) == true);
	CHECK(std::get<std::string>(snap->controls.at("tema")) == "tema_azul");

	// Check scene properties directly match
	CHECK(std::get<std::string>(engine.scene().get_property_effective("layers.linha1texto.text").value()) ==
	      "Saved Name");
	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha1border.fill").value()) ==
	      Color{0x11, 0x22, 0x33, 0xff});
	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha2border.fill").value()) ==
	      Color{0x11, 0x22, 0x33, 0xff});
	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha1.fill").value()) ==
	      Color{0x0b, 0x2a, 0x5b, 0xff});

	// TemplateLoadedEvent emitted with NXG-W004 warning for discarded persisted value
	bool saw_loaded = false;
	bool saw_discard_warning = false;
	for (const auto &ev : sink.events) {
		if (const auto *le = std::get_if<TemplateLoadedEvent>(&ev)) {
			saw_loaded = true;
			for (const auto &w : le->warnings) {
				if (w.code == "NXG-W004") {
					saw_discard_warning = true;
				}
			}
		}
	}
	CHECK(saw_loaded);
	CHECK(saw_discard_warning);
	sink.events.clear();

	// Validation error codes
	CHECK(engine.set_control("nonexistent", std::string("x")).error().code == "NXG-R001");
	CHECK(engine.set_control("linha1", true).error().code == "NXG-R002");
	CHECK(engine.set_control("tema", std::string("nonexistent_theme")).error().code == "NXG-R002");
	CHECK(engine.run_action("nonexistent_action").error().code == "NXG-R003");
	CHECK(engine.play("nonexistent_clip").error().code == "NXG-R003");

	// Apply dropdown state ("tema_vermelho"), multi-bind color, and atomic set_many + action
	CHECK(engine.set_control("tema", std::string("tema_vermelho"), ChangeOrigin::WebSocket).is_ok());
	CHECK(engine.set_many({ControlKeyValue{"linha1", false, std::string("Ana Costa")},
			       ControlKeyValue{"linha2", false, std::string("Jornalista")}},
			      ChangeOrigin::Ui)
		      .is_ok());
	CHECK(engine.run_action("show", ChangeOrigin::Hotkey).is_ok());

	engine.tick(1.0f / 60.0f);

	const auto snap2 = engine.snapshot();
	CHECK(std::get<std::string>(snap2->controls.at("linha1")) == "Ana Costa");
	CHECK(std::get<std::string>(snap2->controls.at("linha2")) == "Jornalista");
	CHECK(std::get<std::string>(snap2->controls.at("tema")) == "tema_vermelho");
	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha1.fill").value()) ==
	      Color{0xb0, 0x00, 0x20, 0xff});
	CHECK(!snap2->active_clips.empty());

	// Verify StateChanged & ClipStarted events arrived
	bool saw_state_changed = false;
	bool saw_clip_started = false;
	for (const auto &ev : sink.events) {
		if (const auto *sc = std::get_if<StateChangedEvent>(&ev)) {
			if (sc->key == "linha1") {
				saw_state_changed = true;
			}
		} else if (std::holds_alternative<ClipStartedEvent>(ev)) {
			saw_clip_started = true;
		}
	}
	CHECK(saw_state_changed);
	CHECK(saw_clip_started);

	// Reload preserves current live control values
	CHECK(engine.reload_template().is_ok());
	engine.wait_for_pending_loads();
	engine.tick(1.0f / 60.0f);

	const auto snap3 = engine.snapshot();
	CHECK(std::get<std::string>(snap3->controls.at("linha1")) == "Ana Costa");
	CHECK(std::get<std::string>(snap3->controls.at("tema")) == "tema_vermelho");
	CHECK(snap3->template_generation > snap2->template_generation);

	// Invalid load preserves active template and emits TemplateErrorEvent
	sink.events.clear();
	CHECK(engine.load_template(invalid_fixtures_dir()).is_ok());
	engine.wait_for_pending_loads();
	engine.tick(1.0f / 60.0f);

	CHECK(engine.template_info().loaded);
	CHECK(engine.template_info().id == "naxtv.gc.test.classic-lower-third");
	bool saw_error_event = false;
	for (const auto &ev : sink.events) {
		if (const auto *te = std::get_if<TemplateErrorEvent>(&ev)) {
			saw_error_event = !te->errors.empty();
		}
	}
	CHECK(saw_error_event);

	// Stop active clip emits ClipFinishedEvent with Stopped
	sink.events.clear();
	CHECK(engine.play("loop_vivo").is_ok());
	engine.tick(1.0f / 60.0f);
	CHECK(engine.stop("loop_vivo").is_ok());
	engine.tick(1.0f / 60.0f);

	bool saw_stopped_finish = false;
	for (const auto &ev : sink.events) {
		if (const auto *cf = std::get_if<ClipFinishedEvent>(&ev)) {
			if (cf->clip == "loop_vivo" && cf->reason == ClipFinishReason::Stopped) {
				saw_stopped_finish = true;
			}
		}
	}
	CHECK(saw_stopped_finish);
}

TEST_CASE("Engine::reset_controls restores all panel controls to template defaults")
{
	Engine engine;
	RecordingSink sink;
	engine.subscribe(&sink);

	auto no_tpl = engine.reset_controls();
	CHECK(no_tpl.is_err());
	CHECK(no_tpl.error().code == "NXG-R004");

	CHECK(engine.load_template(repo_template_dir()).is_ok());
	engine.wait_for_pending_loads();
	engine.tick(1.0f / 60.0f);

	// Mutate every control away from defaults
	CHECK(engine.set_many({ControlKeyValue{"linha1", false, std::string("Carlos Silva")},
			       ControlKeyValue{"linha2", false, std::string("Repórter")},
			       ControlKeyValue{"tema", false, std::string("tema_vermelho")},
			       ControlKeyValue{"cor_borda", false, Color{0x00, 0xff, 0x00, 0xff}},
			       ControlKeyValue{"aovivo", false, false}},
			      ChangeOrigin::Ui)
		      .is_ok());
	engine.tick(1.0f / 60.0f);

	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha1.fill").value()) ==
	      Color{0xb0, 0x00, 0x20, 0xff});
	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha1border.fill").value()) ==
	      Color{0x00, 0xff, 0x00, 0xff});
	CHECK(std::get<bool>(engine.scene().get_property_effective("layers.tag_aovivo.visible").value()) == false);

	sink.events.clear();
	CHECK(engine.reset_controls(ChangeOrigin::Ui).is_ok());
	engine.tick(1.0f / 60.0f);

	const auto snap = engine.snapshot();
	REQUIRE(snap != nullptr);
	CHECK(std::get<std::string>(snap->controls.at("linha1")).empty());
	CHECK(std::get<std::string>(snap->controls.at("linha2")).empty());
	CHECK(std::get<std::string>(snap->controls.at("tema")) == "tema_azul");
	CHECK(std::get<Color>(snap->controls.at("cor_borda")) == Color{0xff, 0xd2, 0x3f, 0xff});
	CHECK(std::get<bool>(snap->controls.at("aovivo")) == true);

	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha1.fill").value()) ==
	      Color{0x0b, 0x2a, 0x5b, 0xff});
	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha1border.fill").value()) ==
	      Color{0xff, 0xd2, 0x3f, 0xff});
	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha2border.fill").value()) ==
	      Color{0xff, 0xd2, 0x3f, 0xff});
	CHECK(std::get<bool>(engine.scene().get_property_effective("layers.tag_aovivo.visible").value()) == true);

	int state_changed_count = 0;
	for (const auto &ev : sink.events) {
		if (const auto *sc = std::get_if<StateChangedEvent>(&ev)) {
			if (!sc->key.empty()) {
				++state_changed_count;
			}
		}
	}
	CHECK(state_changed_count == 5);
}

TEST_CASE("Engine snapshot is published on demand and tick_count advances")
{
	Engine engine;
	REQUIRE(engine.load_template(repo_template_dir()).is_ok());
	engine.wait_for_pending_loads();
	engine.tick(1.0f / 60.0f);

	const auto s1 = engine.snapshot();
	const uint64_t t1 = engine.tick_count();
	for (int i = 0; i < 10; ++i) {
		engine.tick(1.0f / 60.0f);
	}
	const auto s2 = engine.snapshot();
	CHECK(engine.tick_count() == t1 + 10);
	CHECK(s1.get() == s2.get());

	REQUIRE(engine.set_control("linha1", std::string("Updated")).is_ok());
	engine.tick(1.0f / 60.0f);
	const auto s3 = engine.snapshot();
	CHECK(s3.get() != s2.get());
	CHECK(std::get<std::string>(s3->controls.at("linha1")) == "Updated");
}

TEST_CASE("Engine::take and reverse sync on set_property and apply_state")
{
	Engine engine;
	RecordingSink sink;
	engine.subscribe(&sink);

	REQUIRE(engine.load_template(repo_template_dir()).is_ok());
	engine.wait_for_pending_loads();
	engine.tick(1.0f / 60.0f);

	// 1. Engine::take atomically updates controls before running action on the same tick
	sink.events.clear();
	auto bad_take = engine.take({ControlKeyValue{"linha1", false, std::string("ShouldNotApply")}}, "missing",
				    ChangeOrigin::WebSocket);
	CHECK(bad_take.is_err());
	CHECK(bad_take.error().code == "NXG-R003");
	engine.tick(1.0f / 60.0f);
	CHECK(std::get<std::string>(engine.snapshot()->controls.at("linha1")).empty());

	REQUIRE(engine.take({ControlKeyValue{"linha1", false, std::string("First Frame")},
			     ControlKeyValue{"linha2", false, std::string("Subtitle")}},
			    "show", ChangeOrigin::WebSocket)
			.is_ok());
	engine.tick(1.0f / 60.0f);
	CHECK(std::get<std::string>(engine.scene().get_property_effective("layers.linha1texto.text").value()) ==
	      "First Frame");
	CHECK(std::get<std::string>(engine.snapshot()->controls.at("linha1")) == "First Frame");
	CHECK(!engine.snapshot()->active_clips.empty());

	// 2. Direct set_property on a bound property updates control snapshot and emits StateChangedEvent with key
	sink.events.clear();
	REQUIRE(engine.set_property("layers.linha1texto.text", std::string("Via Path"), ChangeOrigin::WebSocket)
			.is_ok());
	engine.tick(1.0f / 60.0f);
	CHECK(std::get<std::string>(engine.snapshot()->controls.at("linha1")) == "Via Path");
	bool saw_reverse_prop = false;
	for (const auto &ev : sink.events) {
		if (const auto *sc = std::get_if<StateChangedEvent>(&ev)) {
			if (sc->key == "linha1" && sc->origin == ChangeOrigin::WebSocket) {
				CHECK(std::get<std::string>(sc->value) == "Via Path");
				saw_reverse_prop = true;
			}
		}
	}
	CHECK(saw_reverse_prop);

	// 3. apply_state updates matching dropdown control ('tema') and emits StateChangedEvent with key
	sink.events.clear();
	REQUIRE(engine.apply_state("tema_vermelho", ChangeOrigin::WebSocket).is_ok());
	engine.tick(1.0f / 60.0f);
	CHECK(std::get<std::string>(engine.snapshot()->controls.at("tema")) == "tema_vermelho");
	CHECK(std::get<Color>(engine.scene().get_property_effective("layers.linha1.fill").value()) ==
	      Color{0xb0, 0x00, 0x20, 0xff});
	bool saw_dropdown_sync = false;
	for (const auto &ev : sink.events) {
		if (const auto *sc = std::get_if<StateChangedEvent>(&ev)) {
			if (sc->key == "tema" && sc->origin == ChangeOrigin::WebSocket) {
				CHECK(std::get<std::string>(sc->value) == "tema_vermelho");
				saw_dropdown_sync = true;
			}
		}
	}
	CHECK(saw_dropdown_sync);
}

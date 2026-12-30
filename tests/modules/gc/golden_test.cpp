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

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <doctest/doctest.h>

#include "modules/gc/core/anim/animator.hpp"
#include "modules/gc/core/engine/engine.hpp"
#include "modules/gc/core/manifest/manifest_validator.hpp"
#include "modules/gc/core/scene/scene.hpp"

using namespace naxtv;
using namespace naxtv::gc;

namespace {

std::filesystem::path get_template_dir()
{
#ifdef NAXTV_SOURCE_DIR
	return std::filesystem::path(NAXTV_SOURCE_DIR) / "tests" / "modules" / "gc" / "fixtures" / "templates" / "classic_lower_third";
#else
	return std::filesystem::path("template");
#endif
}

std::filesystem::path get_default_template_dir()
{
#ifdef NAXTV_SOURCE_DIR
	return std::filesystem::path(NAXTV_SOURCE_DIR) / "templates" / "gc" / "default";
#else
	return std::filesystem::path("templates/gc/default");
#endif
}

std::string expected_hhmmss(std::time_t epoch)
{
	std::tm tm_val{};
#ifdef _WIN32
	localtime_s(&tm_val, &epoch);
#else
	localtime_r(&epoch, &tm_val);
#endif
	char buf[16];
	std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tm_val.tm_hour, tm_val.tm_min, tm_val.tm_sec);
	return std::string(buf);
}

std::string get_prop_string(const Scene &scene, std::string_view layer, std::string_view prop)
{
	auto res = scene.get_layer_property_effective(layer, prop);
	if (!res.is_ok()) {
		return {};
	}
	if (const auto *val = std::get_if<std::string>(&res.value())) {
		return *val;
	}
	return {};
}

double get_prop_double(const Scene &scene, std::string_view layer, std::string_view prop)
{
	auto res = scene.get_layer_property_effective(layer, prop);
	if (!res.is_ok()) {
		return 0.0;
	}
	if (const auto *val = std::get_if<double>(&res.value())) {
		return *val;
	}
	return 0.0;
}

} // namespace

TEST_SUITE("core::anim::golden")
{
	TEST_CASE("Template main.in and main.out 60fps golden evaluation")
	{
		const auto tpl_dir = get_template_dir();
		TemplateLoadResult res = load_template_package(tpl_dir);
		REQUIRE(res.is_ok());
		REQUIRE(res.loaded.has_value());

		const LoadedTemplate &tpl = *res.loaded;
		Scene scene = Scene::from_template(tpl, true);
		Animator animator;
		animator.set_target(&tpl.manifest, &scene, true);

		// 1. Validate initial state ('offair')
		CHECK(get_prop_double(scene, "linha1", "scaleX") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "linha2", "scaleX") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "linha1mask", "scaleX") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "linha2mask", "scaleX") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "logo", "scale") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "tag_aovivo", "opacity") == doctest::Approx(0.0));

		// 2. Trigger action 'show'
		REQUIRE(animator.run_action("show").is_ok());
		CHECK(animator.is_clip_active("main.in"));

		constexpr double dt_60fps = 1.0 / 60.0;

		// Tick through 120 frames (2.0 seconds)
		struct FrameSnapshot {
			int frame{0};
			double linha1_scale_x{0.0};
			double linha1mask_scale_x{0.0};
			double linha1border_scale_x{0.0};
			double linha2_scale_x{0.0};
			double linha2mask_scale_x{0.0};
			double logo_scale{0.0};
			double tag_opacity{0.0};
		};

		std::vector<FrameSnapshot> snapshots;

		for (int frame = 0; frame <= 120; ++frame) {
			if (frame > 0) {
				animator.tick(dt_60fps);
			}

			if (frame == 0 || frame == 15 || frame == 30 || frame == 45 || frame == 60 || frame == 90 ||
			    frame == 120) {
				snapshots.push_back(FrameSnapshot{
					frame,
					get_prop_double(scene, "linha1", "scaleX"),
					get_prop_double(scene, "linha1mask", "scaleX"),
					get_prop_double(scene, "linha1border", "scaleX"),
					get_prop_double(scene, "linha2", "scaleX"),
					get_prop_double(scene, "linha2mask", "scaleX"),
					get_prop_double(scene, "logo", "scale"),
					get_prop_double(scene, "tag_aovivo", "opacity"),
				});
			}
		}

		// Verify key choreography milestones of main.in:
		// Frame 0: still at offair start
		CHECK(snapshots[0].linha1_scale_x == doctest::Approx(0.0));
		CHECK(snapshots[0].linha1mask_scale_x == doctest::Approx(0.0));
		CHECK(snapshots[0].linha1border_scale_x == doctest::Approx(0.0));
		CHECK(snapshots[0].logo_scale == doctest::Approx(0.0));

		// Frame 15 (~0.25s): logo is animating with outBack (reaches > 0.8), border leads as a trail, linha1 and its mask expand in lockstep
		CHECK(snapshots[1].logo_scale > 0.7);
		CHECK(snapshots[1].linha1border_scale_x > snapshots[1].linha1_scale_x);
		CHECK(snapshots[1].linha1_scale_x == doctest::Approx(snapshots[1].linha1mask_scale_x).epsilon(1e-2));

		// Frame 30 (~0.5s): logo has reached overshoot (~1.0), linha1 width is close to 1, linha2 and its mask expand in lockstep
		CHECK(snapshots[2].logo_scale > 0.95);
		CHECK(snapshots[2].linha1_scale_x > 0.7);
		CHECK(snapshots[2].linha1_scale_x == doctest::Approx(snapshots[2].linha1mask_scale_x).epsilon(1e-2));
		CHECK(snapshots[2].linha2_scale_x > 0.0);
		CHECK(snapshots[2].linha2_scale_x == doctest::Approx(snapshots[2].linha2mask_scale_x).epsilon(1e-2));

		// Frame 60 (1.0s): linha1 and logo have settled, linha2 is in final expansion stage
		CHECK(snapshots[4].linha1_scale_x > 0.95);
		CHECK(snapshots[4].linha1mask_scale_x > 0.95);
		CHECK(snapshots[4].linha2_scale_x > 0.95);
		CHECK(snapshots[4].logo_scale == doctest::Approx(1.0).epsilon(1e-2));

		// Frame 90 (1.5s): main.in has fully settled at rest position (scaleX = 1)
		CHECK(snapshots[5].linha1_scale_x == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(snapshots[5].linha1mask_scale_x == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(snapshots[5].linha1border_scale_x == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(snapshots[5].linha2_scale_x == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(snapshots[5].linha2mask_scale_x == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(snapshots[5].logo_scale == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(snapshots[5].tag_opacity == doctest::Approx(1.0).epsilon(1e-2));

		// Frame 90 and 120: loop_vivo is active (tag_aovivo_dot opacity is pulsing)
		CHECK(animator.is_clip_active("loop_vivo"));
		CHECK(!animator.is_clip_active("main.in"));

		// 3. Trigger action 'hide'
		REQUIRE(animator.run_action("hide").is_ok());
		CHECK(animator.is_clip_active("main.out"));

		// Tick through 70 frames (~1.17 seconds) of out animation
		for (int frame = 1; frame <= 70; ++frame) {
			animator.tick(dt_60fps);
		}

		// At the end of hide, all elements are back to offair positions (scaleX = 0)
		CHECK(get_prop_double(scene, "linha1", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "linha2", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "linha1mask", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "linha2mask", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "logo", "scale") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "tag_aovivo", "opacity") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(!animator.is_clip_active("loop_vivo"));
	}

	TEST_CASE("Default broadcast template full choreography, buffered edits, empty lines, clock, themes, and queues")
	{
		Engine engine;
		std::time_t mock_time = 1700000040;
		engine.set_clock_provider([&mock_time]() { return mock_time; });

		REQUIRE(engine.load_template(get_default_template_dir()).is_ok());
		engine.wait_for_pending_loads();
		engine.tick(1.0f / 60.0f);

		constexpr float dt = 1.0f / 60.0f;
		auto step_frames = [&](int n) {
			for (int i = 0; i < n; ++i) {
				engine.tick(dt);
			}
		};

		const Scene &scene = engine.scene();

		// 1. Initial 'offair' state: bug OFF, GC 100% closed, clock closed with current HH:mm:ss
		CHECK(get_prop_double(scene, "bug_off", "opacity") == doctest::Approx(1.0));
		CHECK(get_prop_double(scene, "bug_on", "opacity") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "bug_live", "opacity") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "bug_live", "y") == doctest::Approx(-36.0));
		CHECK(get_prop_double(scene, "gc_borda_mask", "scaleX") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "relogio_mask", "scaleX") == doctest::Approx(0.0));
		CHECK(get_prop_string(scene, "relogio_txt", "text") == expected_hhmmss(mock_time));

		// 2. Bug AO VIVO toggle ON (set_control) and OFF (toggle_control)
		REQUIRE(engine.set_control("logo_aovivo", true, ChangeOrigin::Ui).is_ok());
		step_frames(35);
		CHECK(get_prop_double(scene, "bug_on", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "bug_off", "opacity") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "bug_live", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "bug_live", "y") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(engine.animator().is_clip_active("loop_vivo"));

		REQUIRE(engine.toggle_control("logo_aovivo", ChangeOrigin::Hotkey).is_ok());
		step_frames(35);
		CHECK(get_prop_double(scene, "bug_on", "opacity") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "bug_off", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "bug_live", "opacity") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "bug_live", "y") == doctest::Approx(-36.0).epsilon(1e-2));
		CHECK_FALSE(engine.animator().is_clip_active("loop_vivo"));

		// 3. Relógio toggle ON, border trail, minute rollover, and OFF (opacity-only text fade)
		REQUIRE(engine.set_control("relogio", true, ChangeOrigin::Ui).is_ok());
		step_frames(6); // ~0.10s: border mask leads content mask
		CHECK(get_prop_double(scene, "relogio_borda_mask", "scaleX") >
		      get_prop_double(scene, "relogio_mask", "scaleX"));
		step_frames(35);
		CHECK(get_prop_double(scene, "relogio_borda_mask", "scaleX") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "relogio_mask", "scaleX") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "relogio_txt", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "relogio_txt", "y") == doctest::Approx(0.0).epsilon(1e-2));

		mock_time += 60;
		engine.tick(dt);
		CHECK(get_prop_string(scene, "relogio_txt", "text") == expected_hhmmss(mock_time));

		REQUIRE(engine.set_control("relogio", false, ChangeOrigin::Ui).is_ok());
		step_frames(6);
		// Closing text animates opacity only (y stays 0)
		CHECK(get_prop_double(scene, "relogio_txt", "y") == doctest::Approx(0.0));
		CHECK(get_prop_double(scene, "relogio_txt", "opacity") < 1.0);
		step_frames(35);
		CHECK(get_prop_double(scene, "relogio_borda_mask", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "relogio_mask", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));

		// 4. Buffered editing does NOT update on-air text until gc.show_text_1
		REQUIRE(engine.set_control("gc1_linha1", std::string("Manchete Principal"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.set_control("gc1_linha2", std::string("Detalhes ao vivo"), ChangeOrigin::Ui).is_ok());
		engine.tick(dt);
		CHECK(get_prop_string(scene, "gc_linha1", "text").empty());
		CHECK(get_prop_string(scene, "gc_linha2", "text").empty());

		// 5. gc.show_text_1 from closed -> opens logo (0.14) first, then bar + 2-line choreography
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		step_frames(20); // during gc.logo.in: border leads mask, logo opacity >= 0.4
		CHECK(get_prop_double(scene, "gc_borda_mask", "scaleX") > get_prop_double(scene, "gc_mask", "scaleX"));
		CHECK(get_prop_double(scene, "gc_logo", "opacity") >= 0.4);

		step_frames(20); // logo finished, bar opening, Line 1 entering centered & enlarged (1.15x)
		CHECK(get_prop_double(scene, "gc_logo", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_string(scene, "gc_linha1", "text") == "Manchete Principal");

		step_frames(22); // Line 1 reached centered (~+22) at scale 1.15 and transitions directly up
		CHECK(get_prop_double(scene, "gc_linha1", "y") == doctest::Approx(22.0).epsilon(0.15));
		CHECK(get_prop_double(scene, "gc_linha1", "scale") == doctest::Approx(1.15).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha2", "opacity") == doctest::Approx(0.0).epsilon(1e-2));

		step_frames(35); // Settled: Line 1 nominal (y=0, scale=1), Line 2 entered (y=0, opacity=1)
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha1", "y") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha1", "scale") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha1", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha2", "y") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha2", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_divisao", "opacity") == doctest::Approx(1.0).epsilon(1e-2));

		// 6. gc.show_logo ignored while open
		REQUIRE(engine.run_action("gc.show_logo", ChangeOrigin::Ui).is_ok());
		step_frames(5);
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(1.0).epsilon(1e-2));

		// 7. gc.show_text_1 while open with unchanged text is a no-op
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		engine.tick(dt);
		CHECK(!engine.animator().is_clip_active("gc.text.swap_out"));

		// 8. Multi-slot isolation and switching (slots 1..3)
		REQUIRE(engine.set_control("gc2_linha1", std::string("Slot 2 Manchete"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.set_control("gc2_linha2", std::string("Slot 2 Subtitulo"), ChangeOrigin::Ui).is_ok());
		engine.tick(dt);
		CHECK(get_prop_string(scene, "gc_linha1", "text") == "Manchete Principal");
		CHECK(std::get<std::string>(engine.snapshot()->controls.at("gc1_linha1")) == "Manchete Principal");

		REQUIRE(engine.run_action("gc.show_text_2", ChangeOrigin::Ui).is_ok());
		step_frames(5);
		CHECK(engine.animator().is_clip_active("gc.text.swap_out"));
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(1.0).epsilon(1e-2));
		step_frames(65);
		CHECK(get_prop_string(scene, "gc_linha1", "text") == "Slot 2 Manchete");
		CHECK(get_prop_string(scene, "gc_linha2", "text") == "Slot 2 Subtitulo");
		CHECK(std::get<std::string>(engine.snapshot()->controls.at("gc1_linha1")) == "Manchete Principal");
		CHECK(get_prop_double(scene, "gc_linha1", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha2", "opacity") == doctest::Approx(1.0).epsilon(1e-2));

		// Direct set_property must not overwrite buffered slot drafts
		REQUIRE(engine.set_property("layers.gc_linha1.text", std::string("Direto WS"), ChangeOrigin::WebSocket)
				.is_ok());
		engine.tick(dt);
		CHECK(get_prop_string(scene, "gc_linha1", "text") == "Direto WS");
		CHECK(std::get<std::string>(engine.snapshot()->controls.at("gc1_linha1")) == "Manchete Principal");
		CHECK(std::get<std::string>(engine.snapshot()->controls.at("gc2_linha1")) == "Slot 2 Manchete");

		// Slot 3 switches cleanly into view
		REQUIRE(engine.set_control("gc3_linha1", std::string("Slot 3 Manchete"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.set_control("gc3_linha2", std::string("Slot 3 Subtitulo"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.run_action("gc.show_text_3", ChangeOrigin::Ui).is_ok());
		step_frames(75);
		CHECK(get_prop_string(scene, "gc_linha1", "text") == "Slot 3 Manchete");
		CHECK(get_prop_string(scene, "gc_linha2", "text") == "Slot 3 Subtitulo");

		// 9. Edit slot 1 and run gc.show_text_1 -> swap_out -> commit -> re-enter without closing bar
		REQUIRE(engine.set_control("gc1_linha1", std::string("Nova Manchete"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.set_control("gc1_linha2", std::string("Detalhes ao vivo"), ChangeOrigin::Ui).is_ok());
		engine.tick(dt);
		CHECK(get_prop_string(scene, "gc_linha1", "text") == "Slot 3 Manchete");
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		step_frames(5);
		CHECK(engine.animator().is_clip_active("gc.text.swap_out"));
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(1.0).epsilon(1e-2));
		step_frames(15);
		CHECK(get_prop_string(scene, "gc_linha1", "text") == "Nova Manchete");
		step_frames(55);
		CHECK(get_prop_double(scene, "gc_linha1", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha2", "opacity") == doctest::Approx(1.0).epsilon(1e-2));

		// 10. Single-line centering (Line 1 only -> +22, scale 1.0; Line 2 only -> -26)
		REQUIRE(engine.set_control("gc1_linha2", std::string(""), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		step_frames(45);
		CHECK(get_prop_double(scene, "gc_linha1", "y") == doctest::Approx(22.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha1", "scale") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha1", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha2", "opacity") == doctest::Approx(0.0).epsilon(1e-2));

		REQUIRE(engine.set_control("gc1_linha1", std::string(""), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.set_control("gc1_linha2", std::string("Somente Linha 2"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		step_frames(45);
		CHECK(get_prop_double(scene, "gc_linha2", "y") == doctest::Approx(-26.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha2", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha1", "opacity") == doctest::Approx(0.0).epsilon(1e-2));

		// 11. Both empty while open -> closes text, stopping at logo (0.14)
		REQUIRE(engine.set_control("gc1_linha2", std::string(""), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		step_frames(45);
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(0.14).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_logo", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_linha2", "opacity") == doctest::Approx(0.0).epsilon(1e-2));

		// 12. Queued mid-entry behaviors
		REQUIRE(engine.run_action("gc.hide_all", ChangeOrigin::Ui).is_ok());
		step_frames(40);
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));

		REQUIRE(engine.set_control("gc1_linha1", std::string("Entrada Completa"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		step_frames(12); // mid gc.logo.in
		CHECK(engine.animator().is_clip_active("gc.logo.in"));
		REQUIRE(engine.set_control("relogio", true, ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.run_action("gc.hide_all", ChangeOrigin::Ui).is_ok());
		step_frames(35);
		CHECK(get_prop_double(scene, "relogio_mask", "scaleX") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") > 0.2);
		step_frames(120);
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_borda_mask", "scaleX") == doctest::Approx(0.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_logo", "opacity") == doctest::Approx(0.0).epsilon(1e-2));

		REQUIRE(engine.set_control("gc1_linha1", std::string("Texto 1"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		step_frames(12);
		REQUIRE(engine.set_control("gc1_linha1", std::string("Texto 2"), ChangeOrigin::Ui).is_ok());
		REQUIRE(engine.run_action("gc.show_text_1", ChangeOrigin::Ui).is_ok());
		step_frames(130);
		CHECK(get_prop_string(scene, "gc_linha1", "text") == "Texto 2");
		CHECK(get_prop_double(scene, "gc_linha1", "opacity") == doctest::Approx(1.0).epsilon(1e-2));
		CHECK(get_prop_double(scene, "gc_mask", "scaleX") == doctest::Approx(1.0).epsilon(1e-2));

		// 13. Theme switching
		REQUIRE(engine.apply_state("tema_plantao", ChangeOrigin::Ui).is_ok());
		step_frames(2);
		CHECK(std::get<Color>(scene.get_property_effective("layers.gc_borda.fill").value()) ==
		      Color{0xe1, 0x1d, 0x48, 0xff});
		CHECK(std::get<Color>(scene.get_property_effective("layers.relogio_borda.fill").value()) ==
		      Color{0xe1, 0x1d, 0x48, 0xff});
	}
}

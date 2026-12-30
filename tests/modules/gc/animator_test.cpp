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

#include "modules/gc/core/anim/animator.hpp"
#include "modules/gc/core/manifest/manifest_types.hpp"
#include "modules/gc/core/scene/scene.hpp"

using namespace naxtv;
using namespace naxtv::gc;

namespace {

LoadedTemplate create_test_template()
{
	LoadedTemplate tpl;
	Manifest &m = tpl.manifest;
	m.schema = 1;
	m.meta.id = "test.animator";
	m.canvas = {1920, 1080, 60.0};
	m.svg = "layout.svg";

	LayerDef l1;
	l1.name = "box";
	l1.type = LayerType::Svg;
	l1.id = "rect_box";
	m.layers.emplace("box", l1);
	m.layer_declaration_order.push_back("box");

	LayerDef l2;
	l2.name = "title";
	l2.type = LayerType::Text;
	l2.id = "txt_title";
	l2.text = "Initial Text";
	m.layers.emplace("title", l2);
	m.layer_declaration_order.push_back("title");

	tpl.svg_info.ordered_ids = {"rect_box", "txt_title"};
	tpl.svg_info.elements_by_id.emplace("rect_box", SvgElementInfo{"rect_box", "rect", {}, 0.0, 0.0, 100.0, 100.0});
	tpl.svg_info.elements_by_id.emplace("txt_title",
					    SvgElementInfo{"txt_title", "rect", {}, 0.0, 100.0, 200.0, 50.0});

	return tpl;
}

} // namespace

TEST_SUITE("core::anim::animator")
{
	TEST_CASE("Single track animation and onEnd hold")
	{
		LoadedTemplate tpl = create_test_template();
		Manifest &m = tpl.manifest;

		ClipDef clip;
		clip.name = "move_box";
		TrackDef t;
		t.layer = "box";
		t.prop = "x";
		t.from = 0.0;
		t.to = 100.0;
		t.start = 0.0;
		t.dur = 1.0;
		t.ease.type = EasingType::Linear;
		clip.tracks.push_back(t);
		clip.on_end = OnEndPolicy::Hold;
		m.animations.emplace(clip.name, clip);

		Scene scene = Scene::from_template(tpl);
		Animator animator;
		animator.set_max_dt(std::nullopt);
		animator.set_target(&m, &scene, false);

		REQUIRE(animator.play("move_box").is_ok());
		CHECK(animator.is_clip_active("move_box"));

		// At start
		animator.tick(0.0);
		auto val_res = scene.get_layer_property_effective("box", "x");
		REQUIRE(val_res.is_ok());
		CHECK(std::get<double>(val_res.value()) == doctest::Approx(0.0));

		// At half duration (0.5s)
		animator.tick(0.5);
		val_res = scene.get_layer_property_effective("box", "x");
		REQUIRE(val_res.is_ok());
		CHECK(std::get<double>(val_res.value()) == doctest::Approx(50.0));

		// At completion (another 0.5s -> 1.0s)
		animator.tick(0.5);
		val_res = scene.get_layer_property_effective("box", "x");
		REQUIRE(val_res.is_ok());
		CHECK(std::get<double>(val_res.value()) == doctest::Approx(100.0));

		// Hold policy should have stored 100 into base and cleared animated override
		const SceneLayer *box_layer = scene.find_layer("box");
		REQUIRE(box_layer != nullptr);
		CHECK(box_layer->props.x.base == doctest::Approx(100.0));
		CHECK(!box_layer->props.x.animated.has_value());
		CHECK(!animator.is_clip_active("move_box"));
	}

	TEST_CASE("onEnd revert restores initial base")
	{
		LoadedTemplate tpl = create_test_template();
		Manifest &m = tpl.manifest;

		ClipDef clip;
		clip.name = "flash_box";
		TrackDef t;
		t.layer = "box";
		t.prop = "opacity";
		t.from = 1.0;
		t.to = 0.0;
		t.dur = 0.4;
		clip.tracks.push_back(t);
		clip.on_end = OnEndPolicy::Revert;
		m.animations.emplace(clip.name, clip);

		Scene scene = Scene::from_template(tpl);
		Animator animator;
		animator.set_max_dt(std::nullopt);
		animator.set_target(&m, &scene, false);

		REQUIRE(animator.play("flash_box").is_ok());
		animator.tick(0.2);
		CHECK(std::get<double>(scene.get_layer_property_effective("box", "opacity").value()) ==
		      doctest::Approx(0.5));

		// Advance past finish
		animator.tick(0.3);
		const SceneLayer *box_layer = scene.find_layer("box");
		REQUIRE(box_layer != nullptr);
		CHECK(box_layer->props.opacity.base == doctest::Approx(1.0));
		CHECK(!box_layer->props.opacity.animated.has_value());
	}

	TEST_CASE("Interruption with from omitted captures current effective value")
	{
		LoadedTemplate tpl = create_test_template();
		Manifest &m = tpl.manifest;

		ClipDef clip_in;
		clip_in.name = "in";
		TrackDef t1;
		t1.layer = "box";
		t1.prop = "x";
		t1.from = -100.0;
		t1.to = 0.0;
		t1.dur = 1.0;
		clip_in.tracks.push_back(t1);
		m.animations.emplace(clip_in.name, clip_in);

		ClipDef clip_out;
		clip_out.name = "out";
		TrackDef t2;
		t2.layer = "box";
		t2.prop = "x";
		// from omitted!
		t2.to = -100.0;
		t2.dur = 0.5;
		clip_out.tracks.push_back(t2);
		m.animations.emplace(clip_out.name, clip_out);

		Scene scene = Scene::from_template(tpl);
		Animator animator;
		animator.set_max_dt(std::nullopt);
		animator.set_target(&m, &scene, false);

		// Start 'in' and advance halfway: -100 to 0 in 1s -> at 0.5s, x = -50
		REQUIRE(animator.play("in").is_ok());
		animator.tick(0.5);
		CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) ==
		      doctest::Approx(-50.0));

		// Interrupt with 'out'
		animator.stop("in");
		REQUIRE(animator.play("out").is_ok());

		// At start of 'out', it captures x = -50. At halfway through 'out' (0.25s), x = -75
		animator.tick(0.25);
		CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) ==
		      doctest::Approx(-75.0));

		// At end of 'out' (another 0.25s), x = -100
		animator.tick(0.25);
		CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) ==
		      doctest::Approx(-100.0));
	}

	TEST_CASE("Trigger with residual time and linked completion")
	{
		LoadedTemplate tpl = create_test_template();
		Manifest &m = tpl.manifest;

		// Parent clip triggers child at 0.03s
		ClipDef parent;
		parent.name = "parent";
		TrackDef pt;
		pt.layer = "box";
		pt.prop = "x";
		pt.from = 0.0;
		pt.to = 10.0;
		pt.dur = 0.05;
		parent.tracks.push_back(pt);

		TriggerDef trig;
		trig.play = "child";
		trig.at = 0.03;
		trig.mode = TriggerMode::Linked;
		parent.triggers.push_back(trig);
		m.animations.emplace(parent.name, parent);

		// Child clip moves title from 0 to 100 in 0.1s
		ClipDef child;
		child.name = "child";
		TrackDef ct;
		ct.layer = "title";
		ct.prop = "size";
		ct.from = 0.0;
		ct.to = 100.0;
		ct.dur = 0.1;
		child.tracks.push_back(ct);
		m.animations.emplace(child.name, child);

		Scene scene = Scene::from_template(tpl);
		Animator animator;
		animator.set_max_dt(std::nullopt);
		animator.set_target(&m, &scene, false);

		REQUIRE(animator.play("parent").is_ok());

		// Tick with dt = 0.05s.
		// Parent passes trigger at 0.03s, so residual time is 0.05 - 0.03 = 0.02s!
		// Child starts at t = 0.02s in the SAME tick.
		// For child with dur = 0.1s: size should be 20.0!
		animator.tick(0.05);

		CHECK(animator.is_clip_active("child"));
		auto size_val = scene.get_layer_property_effective("title", "size");
		REQUIRE(size_val.is_ok());
		CHECK(std::get<double>(size_val.value()) == doctest::Approx(20.0).epsilon(1e-4));

		// Parent tracks completed at 0.05s, but because child is linked, parent is still active!
		CHECK(animator.is_clip_active("parent"));

		// Advance child to completion (remaining 0.08s)
		animator.tick(0.08);
		CHECK(!animator.is_clip_active("child"));
		CHECK(!animator.is_clip_active("parent"));
	}

	TEST_CASE("Actions with delay and states")
	{
		LoadedTemplate tpl = create_test_template();
		Manifest &m = tpl.manifest;

		// Define a state
		StateDef st;
		st.name = "test_state";
		st.entries.push_back(StateEntryDef{"", "layers.box.x", 42.0});
		m.states.emplace("test_state", st);

		// Define an action with delay
		naxtv::gc::ActionDef delayed_act;
		delayed_act.name = "apply_delayed";
		ActionStepDef step1;
		step1.type = ActionStepType::Set;
		step1.target = "test_state";
		step1.delay = 0.5;
		delayed_act.steps.push_back(step1);
		m.actions.emplace("apply_delayed", std::move(delayed_act));

		Scene scene = Scene::from_template(tpl);
		Animator animator;
		animator.set_max_dt(std::nullopt);
		animator.set_target(&m, &scene, false);

		REQUIRE(animator.run_action("apply_delayed").is_ok());

		// Before delay
		animator.tick(0.2);
		CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) == doctest::Approx(0.0));

		// After delay expires (0.3s more -> total 0.5s)
		animator.tick(0.3);
		CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) ==
		      doctest::Approx(42.0));
	}

	TEST_CASE("Looping clip re-fires at=0 trigger on wrap-around")
	{
		LoadedTemplate tpl = create_test_template();
		Manifest &m = tpl.manifest;

		ClipDef pulse;
		pulse.name = "pulse";
		TrackDef pt;
		pt.layer = "box";
		pt.prop = "opacity";
		pt.from = 1.0;
		pt.to = 0.2;
		pt.dur = 0.2;
		pulse.tracks.push_back(pt);
		pulse.on_end = OnEndPolicy::Revert;
		m.animations.emplace(pulse.name, pulse);

		ClipDef looper;
		looper.name = "looper";
		looper.loop = true;
		looper.duration = 0.5;
		TriggerDef trig;
		trig.play = "pulse";
		trig.event_kind = TriggerEventKind::AtTime;
		trig.at = 0.0;
		trig.mode = TriggerMode::Detached;
		looper.triggers.push_back(trig);
		m.animations.emplace(looper.name, looper);

		Scene scene = Scene::from_template(tpl);
		Animator animator;
		animator.set_max_dt(std::nullopt);

		int pulse_starts = 0;
		AnimatorEventCallbacks cbs;
		cbs.on_clip_started = [&](std::string_view name, std::optional<std::string_view>) {
			if (name == "pulse") {
				++pulse_starts;
			}
		};
		animator.set_event_callbacks(std::move(cbs));
		animator.set_target(&m, &scene, false);

		REQUIRE(animator.play("looper").is_ok());
		CHECK(pulse_starts == 1);

		// Advance through 2 full loop iterations (1.1s total)
		animator.tick(0.3);
		CHECK(pulse_starts == 1);
		animator.tick(0.25); // crosses t=0.5 wrap-around -> t=0.05
		CHECK(pulse_starts == 2);
		animator.tick(0.5); // crosses t=1.0 wrap-around -> t=0.05
		CHECK(pulse_starts == 3);
	}

	TEST_CASE("Interrupting clip with onEnd revert restores true base value")
	{
		LoadedTemplate tpl = create_test_template();
		Manifest &m = tpl.manifest;

		ClipDef clip_a;
		clip_a.name = "clip_a";
		TrackDef ta;
		ta.layer = "box";
		ta.prop = "x";
		ta.from = 0.0;
		ta.to = 200.0;
		ta.dur = 1.0;
		clip_a.tracks.push_back(ta);
		clip_a.retrigger = RetriggerPolicy::Restart;
		m.animations.emplace(clip_a.name, clip_a);

		ClipDef clip_b;
		clip_b.name = "clip_b";
		TrackDef tb;
		tb.layer = "box";
		tb.prop = "x";
		tb.to = 400.0; // from omitted -> captures mid-flight effective value (100.0)
		tb.dur = 0.4;
		clip_b.tracks.push_back(tb);
		clip_b.on_end = OnEndPolicy::Revert;
		m.animations.emplace(clip_b.name, clip_b);

		Scene scene = Scene::from_template(tpl);
		// Set true base value = 10.0
		REQUIRE(scene.set_layer_property_base("box", "x", 10.0).is_ok());

		Animator animator;
		animator.set_max_dt(std::nullopt);
		animator.set_target(&m, &scene, false);

		REQUIRE(animator.play("clip_a").is_ok());
		animator.tick(0.5); // clip_a effective x = 100.0, true base = 10.0
		CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) ==
		      doctest::Approx(100.0));

		// Stop clip_a and start clip_b on same tick
		REQUIRE(animator.stop("clip_a").is_ok());
		REQUIRE(animator.play("clip_b").is_ok());
		animator.tick(0.0); // clip_b captures effective=100.0 as from, true base=10.0 as initial_base_value
		animator.tick(0.5); // clip_b finishes and reverts -> must restore 10.0, not 100.0

		const SceneLayer *box = scene.find_layer("box");
		REQUIRE(box != nullptr);
		CHECK(box->props.x.base == doctest::Approx(10.0));
		CHECK(!box->props.x.animated.has_value());
	}
}

TEST_CASE("animator_collect_active_clips_debug_reports_times_durations_and_loops")
{
	naxtv::gc::Manifest m;
	m.canvas = {1920, 1080, 60.0};
	naxtv::gc::LayerDef box;
	box.name = "box";
	box.type = naxtv::gc::LayerType::Svg;
	box.id = "box";
	m.layers["box"] = box;

	naxtv::gc::ClipDef slide;
	slide.name = "slide";
	naxtv::gc::TrackDef tr;
	tr.layer = "box";
	tr.prop = "x";
	tr.from = naxtv::gc::PropertyValue{0.0};
	tr.to = naxtv::gc::PropertyValue{100.0};
	tr.dur = 1.0;
	slide.tracks.push_back(tr);
	m.animations["slide"] = slide;

	naxtv::gc::ClipDef pulse;
	pulse.name = "pulse";
	pulse.loop = true;
	pulse.duration = 2.0;
	naxtv::gc::TrackDef tr2;
	tr2.layer = "box";
	tr2.prop = "opacity";
	tr2.from = naxtv::gc::PropertyValue{1.0};
	tr2.to = naxtv::gc::PropertyValue{0.5};
	tr2.dur = 2.0;
	pulse.tracks.push_back(tr2);
	m.animations["pulse"] = pulse;

	naxtv::gc::LoadedTemplate tpl;
	tpl.manifest = m;
	naxtv::gc::Scene scene = naxtv::gc::Scene::from_template(tpl, false);

	naxtv::gc::Animator anim;
	anim.set_target(&m, &scene, false);
	REQUIRE(anim.play("slide").is_ok());
	REQUIRE(anim.play("pulse").is_ok());

	anim.tick(0.1);
	anim.tick(0.1);
	anim.tick(0.05);

	std::vector<naxtv::gc::ActiveClipDebugInfo> info;
	info.reserve(8);
	const void *initial_ptr = info.data();
	anim.collect_active_clips_debug(info);

	REQUIRE(info.size() == 2);
	CHECK(info.data() == initial_ptr);
	CHECK(info[0].name == "slide");
	CHECK(info[0].time == doctest::Approx(0.25));
	CHECK(info[0].duration == doctest::Approx(1.0));
	CHECK_FALSE(info[0].loop);

	CHECK(info[1].name == "pulse");
	CHECK(info[1].time == doctest::Approx(0.25));
	CHECK(info[1].duration == doctest::Approx(2.0));
	CHECK(info[1].loop);

	REQUIRE(anim.stop("slide").is_ok());
	anim.tick(0.016);
	anim.collect_active_clips_debug(info);
	REQUIRE(info.size() == 1);
	CHECK(info[0].name == "pulse");
}

TEST_CASE("Action queues default to queued execution, isolate lanes, ignore loops, and support interrupt")
{
	naxtv::gc::Manifest m;
	m.schema = 1;
	m.meta.id = "test.queues";
	m.meta.name = "Queue Test";
	m.canvas = {1920, 1080, 60.0};

	naxtv::gc::LayerDef box;
	box.name = "box";
	box.type = naxtv::gc::LayerType::Svg;
	box.id = "box";
	m.layers["box"] = box;
	m.layer_declaration_order.push_back("box");

	naxtv::gc::LayerDef clock_layer;
	clock_layer.name = "clock_box";
	clock_layer.type = naxtv::gc::LayerType::Svg;
	clock_layer.id = "clock_box";
	m.layers["clock_box"] = clock_layer;
	m.layer_declaration_order.push_back("clock_box");

	naxtv::gc::ClipDef enter;
	enter.name = "enter";
	enter.tracks.push_back(naxtv::gc::TrackDef{"", "box", "x", 0.0, 100.0, {}, false, 0.0, 0.5});
	m.animations["enter"] = enter;

	naxtv::gc::ClipDef exit;
	exit.name = "exit";
	exit.tracks.push_back(naxtv::gc::TrackDef{"", "box", "x", std::nullopt, 0.0, {}, false, 0.0, 0.4});
	m.animations["exit"] = exit;

	naxtv::gc::ClipDef clock_in;
	clock_in.name = "clock_in";
	clock_in.tracks.push_back(naxtv::gc::TrackDef{"", "clock_box", "opacity", 0.0, 1.0, {}, false, 0.0, 0.3});
	m.animations["clock_in"] = clock_in;

	naxtv::gc::ClipDef looper;
	looper.name = "looper";
	looper.loop = true;
	looper.duration = 1.0;
	looper.tracks.push_back(naxtv::gc::TrackDef{"", "box", "opacity", 1.0, 0.5, {}, false, 0.0, 1.0});
	m.animations["looper"] = looper;

	naxtv::gc::ActionDef act_enter;
	act_enter.name = "enter";
	act_enter.queue = "main";
	act_enter.policy = naxtv::gc::ActionPolicy::Queue;
	act_enter.steps.push_back(naxtv::gc::ActionStepDef{"", naxtv::gc::ActionStepType::Play, "looper"});
	act_enter.steps.push_back(naxtv::gc::ActionStepDef{"", naxtv::gc::ActionStepType::Play, "enter"});
	m.actions["enter"] = act_enter;

	naxtv::gc::ActionDef act_exit;
	act_exit.name = "exit";
	act_exit.queue = "main";
	act_exit.policy = naxtv::gc::ActionPolicy::Queue;
	act_exit.steps.push_back(naxtv::gc::ActionStepDef{"", naxtv::gc::ActionStepType::Play, "exit"});
	m.actions["exit"] = act_exit;

	naxtv::gc::ActionDef act_clock;
	act_clock.name = "clock";
	act_clock.queue = "clock";
	act_clock.policy = naxtv::gc::ActionPolicy::Queue;
	act_clock.steps.push_back(naxtv::gc::ActionStepDef{"", naxtv::gc::ActionStepType::Play, "clock_in"});
	m.actions["clock"] = act_clock;

	naxtv::gc::ActionDef act_interrupt;
	act_interrupt.name = "panic_exit";
	act_interrupt.queue = "main";
	act_interrupt.policy = naxtv::gc::ActionPolicy::Interrupt;
	act_interrupt.steps.push_back(naxtv::gc::ActionStepDef{"", naxtv::gc::ActionStepType::Play, "exit"});
	m.actions["panic_exit"] = act_interrupt;

	naxtv::gc::LoadedTemplate tpl;
	tpl.manifest = m;
	naxtv::gc::Scene scene = naxtv::gc::Scene::from_template(tpl, false);

	naxtv::gc::Animator anim;
	anim.set_max_dt(std::nullopt);
	anim.set_target(&m, &scene, false);

	// 1. Trigger enter (starts looper + enter in queue "main"), then immediately trigger exit ("main") & clock ("clock")
	REQUIRE(anim.run_action("enter").is_ok());
	REQUIRE(anim.run_action("exit").is_ok());
	REQUIRE(anim.run_action("clock").is_ok());

	// At t=0.25: "enter" is still active (NOT interrupted by "exit"), while "clock_in" runs in parallel!
	anim.tick(0.25);
	CHECK(anim.is_clip_active("enter"));
	CHECK(!anim.is_clip_active("exit"));
	CHECK(anim.is_clip_active("clock_in"));
	CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) == doctest::Approx(50.0));
	CHECK(std::get<double>(scene.get_layer_property_effective("clock_box", "opacity").value()) > 0.8);

	// At t=0.50: "enter" completes and "exit" automatically drains & starts on the same tick; looper remains active
	anim.tick(0.25);
	CHECK(!anim.is_clip_active("enter"));
	CHECK(anim.is_clip_active("exit"));
	CHECK(anim.is_clip_active("looper"));
	CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) == doctest::Approx(100.0));

	// At t=0.90: "exit" finishes cleanly at x=0 (looper never blocked "exit" from starting)
	anim.tick(0.40);
	CHECK(!anim.is_clip_active("exit"));
	CHECK(anim.is_clip_active("looper"));
	CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) == doctest::Approx(0.0));

	// 2. Test explicit policy: "interrupt" cancels active non-looping clip in "main" immediately
	REQUIRE(anim.run_action("enter").is_ok());
	anim.tick(0.25);
	CHECK(anim.is_clip_active("enter"));
	CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) == doctest::Approx(50.0));

	REQUIRE(anim.run_action("panic_exit").is_ok());
	CHECK(anim.is_clip_active("exit"));
	anim.tick(0.20);
	CHECK(!anim.is_clip_active("enter"));
	CHECK(anim.is_clip_active("exit"));
	CHECK(std::get<double>(scene.get_layer_property_effective("box", "x").value()) == doctest::Approx(25.0));
}

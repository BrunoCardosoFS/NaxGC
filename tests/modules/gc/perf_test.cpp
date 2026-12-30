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

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <new>

#include "modules/gc/core/engine/engine.hpp"

namespace {

thread_local bool g_count_allocations = false;
thread_local std::size_t g_alloc_count = 0;

struct ScopedAllocCounter {
	ScopedAllocCounter() noexcept
	{
		g_alloc_count = 0;
		g_count_allocations = true;
	}
	~ScopedAllocCounter() noexcept { g_count_allocations = false; }

	std::size_t count() const noexcept { return g_alloc_count; }
};

void *checked_malloc(std::size_t size)
{
	if (g_count_allocations) {
		++g_alloc_count;
	}
	void *p = std::malloc(size == 0 ? 1 : size);
	if (!p) {
		throw std::bad_alloc();
	}
	return p;
}

std::filesystem::path repo_template_dir()
{
	return std::filesystem::path(NAXTV_SOURCE_DIR) / "templates" / "gc" / "default";
}

} // namespace

void *operator new(std::size_t size)
{
	return checked_malloc(size);
}

void *operator new[](std::size_t size)
{
	return checked_malloc(size);
}

void operator delete(void *ptr) noexcept
{
	std::free(ptr);
}

void operator delete(void *ptr, std::size_t) noexcept
{
	std::free(ptr);
}

void operator delete[](void *ptr) noexcept
{
	std::free(ptr);
}

void operator delete[](void *ptr, std::size_t) noexcept
{
	std::free(ptr);
}

TEST_CASE("zero_allocations_idle_steady_state")
{
	naxtv::gc::Engine engine;
	std::time_t mock_time = 1700000040;
	engine.set_clock_provider([&mock_time]() { return mock_time; });
	REQUIRE(engine.load_template(repo_template_dir()).is_ok());
	engine.wait_for_pending_loads();

	// Warmup ticks to finalize initial snapshot & internal state
	for (int i = 0; i < 5; ++i) {
		engine.tick(1.0f / 60.0f);
	}

	std::size_t allocs = 0;
	{
		ScopedAllocCounter counter;
		for (int i = 0; i < 1000; ++i) {
			engine.tick(1.0f / 60.0f);
		}
		allocs = counter.count();
	}
	CHECK(allocs == 0);
}

TEST_CASE("zero_allocations_loop_vivo_steady_state")
{
	naxtv::gc::Engine engine;
	std::time_t mock_time = 1700000040;
	engine.set_clock_provider([&mock_time]() { return mock_time; });
	REQUIRE(engine.load_template(repo_template_dir()).is_ok());
	engine.wait_for_pending_loads();
	engine.tick(1.0f / 60.0f);

	REQUIRE(engine.play("loop_vivo").is_ok());

	// Warmup ticks so ClipInstance & track states are active and scratch buffers warm
	for (int i = 0; i < 5; ++i) {
		engine.tick(1.0f / 60.0f);
	}

	std::size_t allocs = 0;
	{
		ScopedAllocCounter counter;
		for (int i = 0; i < 1000; ++i) {
			engine.tick(1.0f / 60.0f);
		}
		allocs = counter.count();
	}
	CHECK(allocs == 0);
}

TEST_CASE("benchmark_template_choreography_10k_ticks")
{
	naxtv::gc::Engine engine;
	std::time_t mock_time = 1700000040;
	engine.set_clock_provider([&mock_time]() { return mock_time; });
	REQUIRE(engine.load_template(repo_template_dir()).is_ok());
	engine.wait_for_pending_loads();
	engine.tick(1.0f / 60.0f);

	REQUIRE(engine.set_control("gc1_linha1", std::string("Maria Oliveira")).is_ok());
	REQUIRE(engine.set_control("gc1_linha2", std::string("Apresentadora")).is_ok());
	REQUIRE(engine.run_action("bug.live").is_ok());
	REQUIRE(engine.run_action("relogio.show").is_ok());
	engine.tick(1.0f / 60.0f);

	constexpr int kTotalTicks = 10000;
	const auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < kTotalTicks; ++i) {
		const int phase = i % 300;
		if (phase == 0) {
			engine.run_action("gc.show_text_1");
		} else if (phase == 180) {
			engine.run_action("gc.hide_all");
		}
		engine.tick(1.0f / 60.0f);
	}
	const auto t1 = std::chrono::steady_clock::now();

	const double total_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
	const double avg_ms = total_ms / static_cast<double>(kTotalTicks);

	MESSAGE("10000 ticks choreography total: ", total_ms, " ms (avg ", avg_ms, " ms/tick)");
	CHECK(avg_ms < 2.0);
}

TEST_CASE("zero_allocations_default_steady_state_with_clock")
{
	naxtv::gc::Engine engine;
	std::time_t mock_time = 1700000040;
	engine.set_clock_provider([&mock_time]() { return mock_time; });
	REQUIRE(engine.load_template(repo_template_dir()).is_ok());
	engine.wait_for_pending_loads();

	// Warmup ticks including clock initialization
	for (int i = 0; i < 5; ++i) {
		engine.tick(1.0f / 60.0f);
	}
	REQUIRE(engine.active_template() != nullptr);

	std::size_t allocs = 0;
	{
		ScopedAllocCounter counter;
		for (int i = 0; i < 1000; ++i) {
			if (i % 60 == 0 && i > 0) {
				// Advance seconds within the same minute
				mock_time += 1;
			}
			engine.tick(1.0f / 60.0f);
		}
		allocs = counter.count();
	}
	CHECK(allocs == 0);
}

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

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

#include "platform/ws/ws_router.hpp"

using namespace naxtv::ws;

TEST_CASE("WsRouter exposes built-in system.get_info and system.list_modules")
{
	WsRouter router("0.2.0", []() {
		return std::vector<ModuleWsInfo>{
			ModuleWsInfo{"gc", "NaxTV GC", "0.2.0", "Character generator", {"gc.play", "gc.stop"}},
			ModuleWsInfo{"layout",
				     "NaxTV Layouts",
				     "0.2.0",
				     "Split-screen layouts",
				     {"layout.apply_preset"}},
		};
	});

	const nlohmann::json info = router.dispatch("system.get_info", nlohmann::json::object());
	CHECK(info["ok"] == true);
	CHECK(info["name"] == "NaxTV");
	CHECK(info["vendor"] == "naxtv");
	CHECK(info["version"] == "0.2.0");
	REQUIRE(info["modules"].is_array());
	REQUIRE(info["modules"].size() == 2);
	CHECK(info["modules"][0]["id"] == "gc");
	CHECK(info["modules"][1]["id"] == "layout");

	const nlohmann::json list = router.dispatch("system.list_modules", nlohmann::json::object());
	CHECK(list["ok"] == true);
	REQUIRE(list["modules"].is_array());
	REQUIRE(list["modules"].size() == 2);
	REQUIRE(list["modules"][0]["requests"].is_array());
	REQUIRE(list["modules"][0]["requests"].size() == 2);
	// Requests must be array-of-objects for libobs obs_data_array_t compatibility
	REQUIRE(list["modules"][0]["requests"][0].is_object());
	CHECK(list["modules"][0]["requests"][0]["name"] == "gc.play");
	CHECK(list["modules"][0]["requests"][1]["name"] == "gc.stop");
}

TEST_CASE("WsRouter registers, dispatches, rejects duplicates, and unregisters routes")
{
	WsRouter router;

	CHECK(router.register_route("gc.ping", [](const nlohmann::json &req) {
		return nlohmann::json{{"ok", true}, {"echo", req.value("msg", "")}};
	}));

	// Reject empty and duplicate routes
	CHECK_FALSE(router.register_route("", [](const nlohmann::json &) { return nlohmann::json::object(); }));
	CHECK_FALSE(router.register_route("gc.ping", [](const nlohmann::json &) { return nlohmann::json::object(); }));
	CHECK_FALSE(router.register_route("system.get_info",
					  [](const nlohmann::json &) { return nlohmann::json::object(); }));

	const auto routes = router.list_routes();
	CHECK(std::find(routes.begin(), routes.end(), "system.get_info") != routes.end());
	CHECK(std::find(routes.begin(), routes.end(), "system.list_modules") != routes.end());
	CHECK(std::find(routes.begin(), routes.end(), "gc.ping") != routes.end());

	const nlohmann::json ok_resp = router.dispatch("gc.ping", nlohmann::json{{"msg", "hello"}});
	CHECK(ok_resp["ok"] == true);
	CHECK(ok_resp["echo"] == "hello");

	CHECK(router.unregister_route("gc.ping"));
	CHECK_FALSE(router.unregister_route("gc.ping"));

	const nlohmann::json unknown = router.dispatch("gc.ping", nlohmann::json::object());
	CHECK(unknown["ok"] == false);
	CHECK(unknown["error"]["code"] == "NXT-W001");
}

TEST_CASE("WsRouter catches handler exceptions and returns NXT-W002")
{
	WsRouter router;
	REQUIRE(router.register_route("test.boom", [](const nlohmann::json &) -> nlohmann::json {
		throw std::runtime_error("unexpected failure");
	}));

	const nlohmann::json resp = router.dispatch("test.boom", nlohmann::json::object());
	CHECK(resp["ok"] == false);
	CHECK(resp["error"]["code"] == "NXT-W002");
}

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

#include <string>

namespace naxtv {

struct ModuleDescriptor {
	std::string id;           // e.g. "gc", "layout"
	std::string display_name; // e.g. "NaxTV GC", "NaxTV Layouts"
	std::string version;
	std::string description;
};

namespace ws {
class VendorHost;
}

class IModule {
public:
	virtual ~IModule() = default;

	virtual const ModuleDescriptor &descriptor() const noexcept = 0;

	// Called during obs_module_load()
	virtual void register_sources() {}
	virtual void register_ui() {}

	// Called when obs-websocket vendor 'naxtv' is ready (after OBS_FRONTEND_EVENT_FINISHED_LOADING)
	virtual void register_ws(ws::VendorHost &host) { (void)host; }

	// Called in reverse module order during shutdown / obs_module_unload()
	virtual void unregister_ws(ws::VendorHost &host) { (void)host; }
	virtual void unregister_ui() {}
	virtual void shutdown() {}
};

} // namespace naxtv

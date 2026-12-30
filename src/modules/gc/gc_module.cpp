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

#include "modules/gc/gc_module.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include "modules/gc/obs/gc_source.hpp"
#include "modules/gc/ui/dock.hpp"
#include "modules/gc/ws/gc_ws_bridge.hpp"

namespace naxtv::gc {

namespace {

class GcModule final : public naxtv::IModule {
public:
	GcModule()
		: descriptor_{
			  "gc",
			  "NaxTV GC",
			  PLUGIN_VERSION ? PLUGIN_VERSION : "0.1.0",
			  "Declarative SVG/JSON character generator",
		  }
	{
	}

	const ModuleDescriptor &descriptor() const noexcept override { return descriptor_; }

	void register_sources() override { obs_register_source(&gc_source_info); }

	void register_ui() override { ui::register_dock(); }

	void register_ws(naxtv::ws::VendorHost &host) override { ws_bridge_.start(host); }

	void unregister_ws(naxtv::ws::VendorHost &host) override { ws_bridge_.stop(host); }

	void unregister_ui() override { ui::unregister_dock(); }

private:
	ModuleDescriptor descriptor_;
	ws::GcWsBridge ws_bridge_;
};

} // namespace

std::unique_ptr<naxtv::IModule> create_gc_module()
{
	return std::make_unique<GcModule>();
}

} // namespace naxtv::gc

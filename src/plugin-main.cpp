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

#include <obs-module.h>
#include <plugin-support.h>

#include "platform/module_registry.hpp"
#include "platform/ws/vendor_host.hpp"

#ifdef NAXTV_MODULE_GC
#include "modules/gc/gc_module.hpp"
#endif

OBS_DECLARE_MODULE()

bool obs_module_load(void)
{
	auto &registry = naxtv::ModuleRegistry::instance();
#ifdef NAXTV_MODULE_GC
	registry.add_module(naxtv::gc::create_gc_module());
#endif
	// Future:
	// #ifdef NAXTV_MODULE_LAYOUT
	// registry.add_module(naxtv::layout::create_layout_module());
	// #endif

	naxtv::ws::VendorHost::instance().set_plugin_version(PLUGIN_VERSION ? PLUGIN_VERSION : "0.1.0");
	registry.load_all();
	naxtv::ws::VendorHost::instance().start_listening();

	blog(LOG_INFO, "[NaxTV] plugin loaded successfully (version %s, %zu module(s))", PLUGIN_VERSION,
	     registry.descriptors().size());
	return true;
}

void obs_module_unload(void)
{
	naxtv::ws::VendorHost::instance().shutdown();
	naxtv::ModuleRegistry::instance().unload_all();
	blog(LOG_INFO, "[NaxTV] plugin unloaded");
}

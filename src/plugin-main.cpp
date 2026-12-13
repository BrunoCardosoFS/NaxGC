/*
NaxGC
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

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include "obs/naxgc_source.hpp"
#include "ui/dock.hpp"
#include "ws/vendor.hpp"

OBS_DECLARE_MODULE()

bool obs_module_load(void)
{
	obs_register_source(&naxgc::naxgc_source_info);
	naxgc::ui::register_dock();
	naxgc::ws::register_vendor();
	blog(LOG_INFO, "[NaxGC] plugin loaded successfully (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	naxgc::ws::unregister_vendor();
	naxgc::ui::unregister_dock();
	blog(LOG_INFO, "[NaxGC] plugin unloaded");
}

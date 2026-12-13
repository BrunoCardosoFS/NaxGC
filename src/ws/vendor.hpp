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

#pragma once

namespace naxgc::ws {

/**
 * Registers the frontend lifecycle hook that initializes the 'naxgc'
 * obs-websocket vendor after OBS_FRONTEND_EVENT_FINISHED_LOADING.
 */
void register_vendor();

/**
 * Unregisters all obs-websocket requests, event sinks, and background relay
 * cleanly on plugin unload. Safe to call multiple times.
 */
void unregister_vendor();

} // namespace naxgc::ws

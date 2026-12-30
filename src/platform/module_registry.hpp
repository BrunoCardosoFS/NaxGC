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

#include <memory>
#include <mutex>
#include <vector>

#include "platform/module.hpp"

namespace naxtv {

class ModuleRegistry {
public:
	static ModuleRegistry &instance();

	void add_module(std::unique_ptr<IModule> module);

	void load_all();
	void register_ws_all(ws::VendorHost &host);
	void unregister_ws_all(ws::VendorHost &host);
	void unload_all();

	std::vector<ModuleDescriptor> descriptors() const;

private:
	ModuleRegistry() = default;

	mutable std::mutex mutex_;
	std::vector<std::unique_ptr<IModule>> modules_;
};

} // namespace naxtv

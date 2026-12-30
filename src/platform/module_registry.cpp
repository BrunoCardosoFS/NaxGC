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

#include "platform/module_registry.hpp"

#include <algorithm>
#include <exception>

#include <obs-module.h>

namespace naxtv {

ModuleRegistry &ModuleRegistry::instance()
{
	static ModuleRegistry registry;
	return registry;
}

void ModuleRegistry::add_module(std::unique_ptr<IModule> module)
{
	if (!module) {
		return;
	}
	const std::string &new_id = module->descriptor().id;
	std::lock_guard<std::mutex> lock(mutex_);
	const bool exists = std::any_of(modules_.begin(), modules_.end(), [&new_id](const auto &existing) {
		return existing && existing->descriptor().id == new_id;
	});
	if (exists) {
		blog(LOG_WARNING, "[NaxTV] Module '%s' already registered; ignoring duplicate", new_id.c_str());
		return;
	}
	modules_.push_back(std::move(module));
}

void ModuleRegistry::load_all()
{
	std::vector<IModule *> snapshot;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		snapshot.reserve(modules_.size());
		for (const auto &mod : modules_) {
			if (mod) {
				snapshot.push_back(mod.get());
			}
		}
	}

	for (IModule *mod : snapshot) {
		try {
			mod->register_sources();
		} catch (const std::exception &ex) {
			blog(LOG_ERROR, "[NaxTV] Exception registering sources for module '%s': %s",
			     mod->descriptor().id.c_str(), ex.what());
		} catch (...) {
			blog(LOG_ERROR, "[NaxTV] Unknown exception registering sources for module '%s'",
			     mod->descriptor().id.c_str());
		}
	}

	for (IModule *mod : snapshot) {
		try {
			mod->register_ui();
		} catch (const std::exception &ex) {
			blog(LOG_ERROR, "[NaxTV] Exception registering UI for module '%s': %s",
			     mod->descriptor().id.c_str(), ex.what());
		} catch (...) {
			blog(LOG_ERROR, "[NaxTV] Unknown exception registering UI for module '%s'",
			     mod->descriptor().id.c_str());
		}
	}
}

void ModuleRegistry::register_ws_all(ws::VendorHost &host)
{
	std::vector<IModule *> snapshot;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		snapshot.reserve(modules_.size());
		for (const auto &mod : modules_) {
			if (mod) {
				snapshot.push_back(mod.get());
			}
		}
	}

	for (IModule *mod : snapshot) {
		try {
			mod->register_ws(host);
		} catch (const std::exception &ex) {
			blog(LOG_ERROR, "[NaxTV] Exception registering WebSocket routes for module '%s': %s",
			     mod->descriptor().id.c_str(), ex.what());
		} catch (...) {
			blog(LOG_ERROR, "[NaxTV] Unknown exception registering WebSocket routes for module '%s'",
			     mod->descriptor().id.c_str());
		}
	}
}

void ModuleRegistry::unregister_ws_all(ws::VendorHost &host)
{
	std::vector<IModule *> snapshot;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		snapshot.reserve(modules_.size());
		for (auto it = modules_.rbegin(); it != modules_.rend(); ++it) {
			if (*it) {
				snapshot.push_back(it->get());
			}
		}
	}

	for (IModule *mod : snapshot) {
		try {
			mod->unregister_ws(host);
		} catch (const std::exception &ex) {
			blog(LOG_ERROR, "[NaxTV] Exception unregistering WebSocket routes for module '%s': %s",
			     mod->descriptor().id.c_str(), ex.what());
		} catch (...) {
			blog(LOG_ERROR, "[NaxTV] Unknown exception unregistering WebSocket routes for module '%s'",
			     mod->descriptor().id.c_str());
		}
	}
}

void ModuleRegistry::unload_all()
{
	std::vector<std::unique_ptr<IModule>> to_destroy;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		to_destroy.swap(modules_);
	}

	for (auto it = to_destroy.rbegin(); it != to_destroy.rend(); ++it) {
		if (!*it) {
			continue;
		}
		try {
			(*it)->unregister_ui();
		} catch (const std::exception &ex) {
			blog(LOG_ERROR, "[NaxTV] Exception unregistering UI for module '%s': %s",
			     (*it)->descriptor().id.c_str(), ex.what());
		} catch (...) {
			blog(LOG_ERROR, "[NaxTV] Unknown exception unregistering UI for module '%s'",
			     (*it)->descriptor().id.c_str());
		}
	}

	for (auto it = to_destroy.rbegin(); it != to_destroy.rend(); ++it) {
		if (!*it) {
			continue;
		}
		try {
			(*it)->shutdown();
		} catch (const std::exception &ex) {
			blog(LOG_ERROR, "[NaxTV] Exception shutting down module '%s': %s",
			     (*it)->descriptor().id.c_str(), ex.what());
		} catch (...) {
			blog(LOG_ERROR, "[NaxTV] Unknown exception shutting down module '%s'",
			     (*it)->descriptor().id.c_str());
		}
	}

	to_destroy.clear();
}

std::vector<ModuleDescriptor> ModuleRegistry::descriptors() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	std::vector<ModuleDescriptor> out;
	out.reserve(modules_.size());
	for (const auto &mod : modules_) {
		if (mod) {
			out.push_back(mod->descriptor());
		}
	}
	return out;
}

} // namespace naxtv

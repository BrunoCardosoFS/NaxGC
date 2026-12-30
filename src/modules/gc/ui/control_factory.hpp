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

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <QWidget>

#include "modules/gc/core/engine/engine.hpp"
#include "modules/gc/core/engine/engine_types.hpp"
#include "modules/gc/core/manifest/manifest_types.hpp"

namespace naxtv::ui {
class CollapsibleSection;
}

namespace naxtv::gc::ui {

struct BoundControlWidget {
	std::string key;
	ControlType type{ControlType::Text};
	QWidget *widget{nullptr};
	std::function<void(const PropertyValue &)> apply_external_value;
	std::function<void()> flush_pending;
	std::function<void()> cancel_pending;
};

struct PanelBuildResult {
	QWidget *container{nullptr};
	std::vector<BoundControlWidget> bindings;
	std::vector<naxtv::ui::CollapsibleSection *> sections;
};

/**
 * Dynamically builds the Qt control hierarchy from a manifest `PanelDef`.
 * Pure Qt6::Widgets + Engine API (no libobs dependency).
 */
PanelBuildResult build_panel_ui(const PanelDef &panel, const ControlValueMap &initial_values,
				std::weak_ptr<Engine> engine, QWidget *parent = nullptr,
				std::function<void(const std::string &)> on_warning = nullptr);

} // namespace naxtv::gc::ui

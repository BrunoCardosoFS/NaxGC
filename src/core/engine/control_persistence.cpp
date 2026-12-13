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

#include "core/engine/control_persistence.hpp"

#include <cmath>
#include <nlohmann/json.hpp>

#include "core/util/color.hpp"

namespace naxgc {

namespace {

using json = nlohmann::json;

bool split_bind_path(std::string_view path, std::string_view &out_layer, std::string_view &out_prop) noexcept
{
	constexpr std::string_view kPrefix = "layers.";
	if (path.rfind(kPrefix, 0) != 0) {
		return false;
	}
	const std::string_view rest = path.substr(kPrefix.size());
	const std::size_t dot = rest.find('.');
	if (dot == std::string_view::npos || dot == 0 || dot + 1 >= rest.size()) {
		return false;
	}
	out_layer = rest.substr(0, dot);
	out_prop = rest.substr(dot + 1);
	return out_prop.find('.') == std::string_view::npos;
}

bool coerce_for_kind(PropertyValue &val, PropertyValueKind kind)
{
	switch (kind) {
	case PropertyValueKind::Bool:
		return std::holds_alternative<bool>(val);
	case PropertyValueKind::Number:
		if (const auto *d = std::get_if<double>(&val)) {
			return std::isfinite(*d);
		}
		return false;
	case PropertyValueKind::String:
		return std::holds_alternative<std::string>(val);
	case PropertyValueKind::Color:
		if (std::holds_alternative<Color>(val)) {
			return true;
		}
		if (const auto *s = std::get_if<std::string>(&val)) {
			auto parsed = parse_color(*s);
			if (parsed.is_ok()) {
				val = parsed.value();
				return true;
			}
		}
		return false;
	}
	return false;
}

} // namespace

const ControlDef *find_control_def(const Manifest &manifest, std::string_view key) noexcept
{
	if (!manifest.panel.has_value() || key.empty()) {
		return nullptr;
	}
	for (const auto &sec : manifest.panel->sections) {
		for (const auto &ctrl : sec.controls) {
			if (ctrl.key == key) {
				return &ctrl;
			}
		}
	}
	return nullptr;
}

std::optional<PropertyValueKind> get_control_bound_kind(const ControlDef &ctrl, const Manifest &manifest) noexcept
{
	if (ctrl.binds.empty()) {
		return std::nullopt;
	}
	std::string_view layer_name;
	std::string_view prop_name;
	if (!split_bind_path(ctrl.binds.front(), layer_name, prop_name)) {
		return std::nullopt;
	}
	auto l_it = manifest.layers.find(std::string(layer_name));
	if (l_it == manifest.layers.end()) {
		return std::nullopt;
	}
	return get_layer_property_kind(l_it->second.type, prop_name);
}

bool coerce_control_value(const ControlDef &ctrl, const Manifest &manifest, PropertyValue &value)
{
	switch (ctrl.type) {
	case ControlType::Text: {
		const auto *s = std::get_if<std::string>(&value);
		if (!s) {
			return false;
		}
		return true;
	}
	case ControlType::Number: {
		const auto *d = std::get_if<double>(&value);
		if (!d || !std::isfinite(*d)) {
			return false;
		}
		if (ctrl.min.has_value() && *d < *ctrl.min) {
			return false;
		}
		if (ctrl.max.has_value() && *d > *ctrl.max) {
			return false;
		}
		return true;
	}
	case ControlType::Toggle:
		return std::holds_alternative<bool>(value);
	case ControlType::Color:
		return coerce_for_kind(value, PropertyValueKind::Color);
	case ControlType::Dropdown: {
		const auto bound_kind = get_control_bound_kind(ctrl, manifest);
		for (const auto &opt : ctrl.options) {
			if (opt.apply.has_value()) {
				if (const auto *s = std::get_if<std::string>(&value)) {
					if (*s == *opt.apply) {
						return true;
					}
				}
			} else if (opt.value.has_value()) {
				PropertyValue candidate = value;
				if (bound_kind.has_value()) {
					if (coerce_for_kind(candidate, *bound_kind) && candidate == *opt.value) {
						value = std::move(candidate);
						return true;
					}
				} else if (candidate == *opt.value) {
					return true;
				}
			}
		}
		return false;
	}
	case ControlType::Button:
	case ControlType::Label:
	case ControlType::Separator:
		return false;
	}
	return false;
}

std::string serialize_persisted_controls_json(const PersistedControlsByTemplate &by_template)
{
	json root = json::object();
	for (const auto &[tpl_id, controls] : by_template) {
		if (tpl_id.empty()) {
			continue;
		}
		json tpl_obj = json::object();
		for (const auto &[key, val] : controls) {
			if (key.empty()) {
				continue;
			}
			std::visit(
				[&](const auto &v) {
					using T = std::decay_t<decltype(v)>;
					if constexpr (std::is_same_v<T, Color>) {
						tpl_obj[key] = v.to_hex_string();
					} else if constexpr (std::is_same_v<T, double>) {
						if (std::isfinite(v)) {
							tpl_obj[key] = v;
						}
					} else {
						tpl_obj[key] = v;
					}
				},
				val);
		}
		root[tpl_id] = std::move(tpl_obj);
	}
	return root.dump();
}

PersistedControlsByTemplate deserialize_persisted_controls_json(std::string_view json_str)
{
	PersistedControlsByTemplate result;
	if (json_str.empty()) {
		return result;
	}

	const json parsed = json::parse(json_str.begin(), json_str.end(), nullptr, false);
	if (parsed.is_discarded() || !parsed.is_object()) {
		return result;
	}

	for (auto tpl_it = parsed.begin(); tpl_it != parsed.end(); ++tpl_it) {
		if (tpl_it.key().empty() || !tpl_it.value().is_object()) {
			continue;
		}
		ControlValueMap map;
		for (auto ctrl_it = tpl_it.value().begin(); ctrl_it != tpl_it.value().end(); ++ctrl_it) {
			if (ctrl_it.key().empty()) {
				continue;
			}
			const json &jv = ctrl_it.value();
			if (jv.is_boolean()) {
				map.emplace(ctrl_it.key(), jv.get<bool>());
			} else if (jv.is_number()) {
				const double d = jv.get<double>();
				if (std::isfinite(d)) {
					map.emplace(ctrl_it.key(), d);
				}
			} else if (jv.is_string()) {
				map.emplace(ctrl_it.key(), jv.get<std::string>());
			}
		}
		if (!map.empty()) {
			result.emplace(tpl_it.key(), std::move(map));
		}
	}

	return result;
}

} // namespace naxgc

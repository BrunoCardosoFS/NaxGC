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

#include <cstdint>
#include <string_view>

namespace naxtv::gc {

enum class PropertyId : uint8_t {
	X = 0,
	Y,
	Scale,
	ScaleX,
	ScaleY,
	Rotation,
	Opacity,
	Visible,
	Fill,
	Stroke,
	StrokeWidth,
	Text,
	Color,
	Size,
	Src,
	Invalid = 255
};

constexpr bool is_content_property(PropertyId id) noexcept
{
	return id == PropertyId::Fill || id == PropertyId::Stroke || id == PropertyId::StrokeWidth ||
	       id == PropertyId::Text || id == PropertyId::Color || id == PropertyId::Size || id == PropertyId::Src;
}

constexpr bool is_transform_property(PropertyId id) noexcept
{
	return id == PropertyId::X || id == PropertyId::Y || id == PropertyId::Scale || id == PropertyId::ScaleX ||
	       id == PropertyId::ScaleY || id == PropertyId::Rotation || id == PropertyId::Opacity ||
	       id == PropertyId::Visible;
}

inline PropertyId parse_property_id(std::string_view prop_name) noexcept
{
	if (prop_name == "x") {
		return PropertyId::X;
	}
	if (prop_name == "y") {
		return PropertyId::Y;
	}
	if (prop_name == "scale") {
		return PropertyId::Scale;
	}
	if (prop_name == "scaleX") {
		return PropertyId::ScaleX;
	}
	if (prop_name == "scaleY") {
		return PropertyId::ScaleY;
	}
	if (prop_name == "rotation") {
		return PropertyId::Rotation;
	}
	if (prop_name == "opacity") {
		return PropertyId::Opacity;
	}
	if (prop_name == "visible") {
		return PropertyId::Visible;
	}
	if (prop_name == "fill") {
		return PropertyId::Fill;
	}
	if (prop_name == "stroke") {
		return PropertyId::Stroke;
	}
	if (prop_name == "strokeWidth") {
		return PropertyId::StrokeWidth;
	}
	if (prop_name == "text") {
		return PropertyId::Text;
	}
	if (prop_name == "color") {
		return PropertyId::Color;
	}
	if (prop_name == "size") {
		return PropertyId::Size;
	}
	if (prop_name == "src") {
		return PropertyId::Src;
	}
	return PropertyId::Invalid;
}

inline bool split_layer_prop_path(std::string_view path, std::string_view &out_layer,
				  std::string_view &out_prop) noexcept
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

inline bool split_var_path(std::string_view path, std::string_view &out_var) noexcept
{
	constexpr std::string_view kPrefix = "vars.";
	if (path.rfind(kPrefix, 0) != 0) {
		return false;
	}
	const std::string_view rest = path.substr(kPrefix.size());
	if (rest.empty() || rest.find('.') != std::string_view::npos) {
		return false;
	}
	out_var = rest;
	return true;
}

inline bool split_control_path(std::string_view path, std::string_view &out_key) noexcept
{
	constexpr std::string_view kPrefix = "controls.";
	if (path.rfind(kPrefix, 0) != 0) {
		return false;
	}
	const std::string_view rest = path.substr(kPrefix.size());
	if (rest.empty() || rest.find('.') != std::string_view::npos) {
		return false;
	}
	out_key = rest;
	return true;
}

} // namespace naxtv::gc

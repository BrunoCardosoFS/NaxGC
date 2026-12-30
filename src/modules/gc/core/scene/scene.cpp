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

#include "modules/gc/core/scene/scene.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace naxtv::gc {

namespace {

Result<Color> extract_color(const PropertyValue &val)
{
	if (const auto *c = std::get_if<Color>(&val)) {
		return Result<Color>::ok(*c);
	}
	if (const auto *s = std::get_if<std::string>(&val)) {
		auto parsed = parse_color(*s);
		if (parsed.is_ok()) {
			return Result<Color>::ok(parsed.value());
		}
	}
	return Result<Color>::err(Error{"NXG-R002", "expected color value (#RRGGBB or #RRGGBBAA)"});
}

Result<double> extract_number(const PropertyValue &val)
{
	if (const auto *d = std::get_if<double>(&val)) {
		if (std::isfinite(*d)) {
			return Result<double>::ok(*d);
		}
	}
	return Result<double>::err(Error{"NXG-R002", "expected finite number value"});
}

Result<bool> extract_bool(const PropertyValue &val)
{
	if (const auto *b = std::get_if<bool>(&val)) {
		return Result<bool>::ok(*b);
	}
	return Result<bool>::err(Error{"NXG-R002", "expected boolean value"});
}

Result<std::string> extract_string(const PropertyValue &val)
{
	if (const auto *s = std::get_if<std::string>(&val)) {
		return Result<std::string>::ok(*s);
	}
	return Result<std::string>::err(Error{"NXG-R002", "expected string value"});
}

double detect_layer_auto_scale(const Manifest &manifest, std::string_view layer_name) noexcept
{
	double max_uniform_scale = 1.0;
	double max_axis_scale = 1.0;

	auto consider_prop = [&](std::string_view prop, const PropertyValue &val) {
		const auto *num = std::get_if<double>(&val);
		if (!num || !std::isfinite(*num)) {
			return;
		}
		const double abs_v = std::abs(*num);
		if (prop == "scale") {
			max_uniform_scale = std::max(max_uniform_scale, abs_v);
		} else if (prop == "scaleX" || prop == "scaleY") {
			max_axis_scale = std::max(max_axis_scale, abs_v);
		}
	};

	for (const auto &[sname, sdef] : manifest.states) {
		(void)sname;
		for (const auto &entry : sdef.entries) {
			std::string_view l_name;
			std::string_view p_name;
			if (split_layer_prop_path(entry.path, l_name, p_name) && l_name == layer_name) {
				consider_prop(p_name, entry.value);
			}
		}
	}

	for (const auto &[cname, cdef] : manifest.animations) {
		(void)cname;
		for (const auto &track : cdef.tracks) {
			if (track.layer != layer_name) {
				continue;
			}
			if (track.from.has_value()) {
				consider_prop(track.prop, *track.from);
			}
			if (track.to.has_value()) {
				consider_prop(track.prop, *track.to);
			}
			for (const auto &kf : track.keys) {
				consider_prop(track.prop, kf.value);
			}
		}
	}

	const double combined = max_uniform_scale * max_axis_scale;
	return std::clamp(combined, kMinAutoRasterScale, kMaxRasterScale);
}

Result<void> apply_property_mutation(SceneLayer &layer, std::string_view prop_name, const PropertyValue &value,
				     bool is_animated, bool &out_transforms_dirty, bool &out_content_dirty)
{
	const auto expected_kind = get_layer_property_kind(layer.type, prop_name);
	if (!expected_kind.has_value()) {
		return Result<void>::err(Error{"NXG-R001", "property '" + std::string(prop_name) +
								   "' does not exist on layer '" + layer.name + "'"});
	}

	auto mutate_scalar = [&](auto &anim_prop, auto &&extracted_res, bool is_content) -> Result<void> {
		if (extracted_res.is_err()) {
			return Result<void>::err(extracted_res.error());
		}
		const bool changed = is_animated ? anim_prop.set_animated(std::move(extracted_res.value()))
						 : anim_prop.set_base(std::move(extracted_res.value()));
		if (changed) {
			if (is_content) {
				layer.content_dirty = true;
				out_content_dirty = true;
			} else {
				out_transforms_dirty = true;
			}
		}
		return Result<void>::ok();
	};

	const PropertyId pid = parse_property_id(prop_name);
	switch (pid) {
	case PropertyId::X:
		return mutate_scalar(layer.props.x, extract_number(value), false);
	case PropertyId::Y:
		return mutate_scalar(layer.props.y, extract_number(value), false);
	case PropertyId::Scale:
		return mutate_scalar(layer.props.scale, extract_number(value), false);
	case PropertyId::ScaleX:
		return mutate_scalar(layer.props.scale_x, extract_number(value), false);
	case PropertyId::ScaleY:
		return mutate_scalar(layer.props.scale_y, extract_number(value), false);
	case PropertyId::Rotation:
		return mutate_scalar(layer.props.rotation, extract_number(value), false);
	case PropertyId::Opacity:
		return mutate_scalar(layer.props.opacity, extract_number(value), false);
	case PropertyId::Visible:
		return mutate_scalar(layer.props.visible, extract_bool(value), false);
	case PropertyId::Fill:
		if (layer.type == LayerType::Svg) {
			auto c_res = extract_color(value);
			if (c_res.is_err()) {
				return Result<void>::err(c_res.error());
			}
			const std::optional<Color> opt_c = c_res.value();
			const bool changed = is_animated ? layer.props.fill.set_animated(opt_c)
							 : layer.props.fill.set_base(opt_c);
			if (changed) {
				layer.content_dirty = true;
				out_content_dirty = true;
			}
			return Result<void>::ok();
		}
		break;
	case PropertyId::Stroke:
		if (layer.type == LayerType::Svg) {
			auto c_res = extract_color(value);
			if (c_res.is_err()) {
				return Result<void>::err(c_res.error());
			}
			const std::optional<Color> opt_c = c_res.value();
			const bool changed = is_animated ? layer.props.stroke.set_animated(opt_c)
							 : layer.props.stroke.set_base(opt_c);
			if (changed) {
				layer.content_dirty = true;
				out_content_dirty = true;
			}
			return Result<void>::ok();
		}
		break;
	case PropertyId::StrokeWidth:
		if (layer.type == LayerType::Svg) {
			auto n_res = extract_number(value);
			if (n_res.is_err()) {
				return Result<void>::err(n_res.error());
			}
			if (n_res.value() < 0.0) {
				return Result<void>::err(Error{"NXG-R002", "strokeWidth must be non-negative"});
			}
			const std::optional<double> opt_w = n_res.value();
			const bool changed = is_animated ? layer.props.stroke_width.set_animated(opt_w)
							 : layer.props.stroke_width.set_base(opt_w);
			if (changed) {
				layer.content_dirty = true;
				out_content_dirty = true;
			}
			return Result<void>::ok();
		}
		break;
	case PropertyId::Text:
		if (layer.type == LayerType::Text) {
			return mutate_scalar(layer.props.text, extract_string(value), true);
		}
		break;
	case PropertyId::Color:
		if (layer.type == LayerType::Text) {
			return mutate_scalar(layer.props.color, extract_color(value), true);
		}
		break;
	case PropertyId::Size:
		if (layer.type == LayerType::Text) {
			auto n_res = extract_number(value);
			if (n_res.is_err()) {
				return Result<void>::err(n_res.error());
			}
			if (n_res.value() <= 0.0) {
				return Result<void>::err(Error{"NXG-R002", "text size must be > 0"});
			}
			return mutate_scalar(layer.props.size, std::move(n_res), true);
		}
		break;
	case PropertyId::Src:
		if (layer.type == LayerType::Image) {
			return mutate_scalar(layer.props.src, extract_string(value), true);
		}
		break;
	case PropertyId::Invalid:
		break;
	}

	return Result<void>::err(Error{"NXG-R001", "property '" + std::string(prop_name) +
							   "' not supported on layer '" + layer.name + "'"});
}

bool apply_fast_mutation(SceneLayer &layer, PropertyId prop_id, const PropertyValue &value, bool is_animated,
			 bool &out_transforms_dirty, bool &out_content_dirty)
{
	auto mutate_num = [&](AnimatableProperty<double> &ap) -> bool {
		const auto *d = std::get_if<double>(&value);
		if (!d || !std::isfinite(*d)) {
			return false;
		}
		const bool changed = is_animated ? ap.set_animated(*d) : ap.set_base(*d);
		if (changed) {
			out_transforms_dirty = true;
		}
		return changed;
	};

	switch (prop_id) {
	case PropertyId::X:
		return mutate_num(layer.props.x);
	case PropertyId::Y:
		return mutate_num(layer.props.y);
	case PropertyId::Scale:
		return mutate_num(layer.props.scale);
	case PropertyId::ScaleX:
		return mutate_num(layer.props.scale_x);
	case PropertyId::ScaleY:
		return mutate_num(layer.props.scale_y);
	case PropertyId::Rotation:
		return mutate_num(layer.props.rotation);
	case PropertyId::Opacity:
		return mutate_num(layer.props.opacity);
	case PropertyId::Visible:
		if (const auto *b = std::get_if<bool>(&value)) {
			const bool changed = is_animated ? layer.props.visible.set_animated(*b)
							 : layer.props.visible.set_base(*b);
			if (changed) {
				out_transforms_dirty = true;
			}
			return changed;
		}
		return false;
	case PropertyId::Fill:
		if (layer.type == LayerType::Svg) {
			if (const auto *c = std::get_if<Color>(&value)) {
				const std::optional<Color> opt_c = *c;
				const bool changed = is_animated ? layer.props.fill.set_animated(opt_c)
								 : layer.props.fill.set_base(opt_c);
				if (changed) {
					layer.content_dirty = true;
					out_content_dirty = true;
				}
				return changed;
			}
		}
		return false;
	case PropertyId::Stroke:
		if (layer.type == LayerType::Svg) {
			if (const auto *c = std::get_if<Color>(&value)) {
				const std::optional<Color> opt_c = *c;
				const bool changed = is_animated ? layer.props.stroke.set_animated(opt_c)
								 : layer.props.stroke.set_base(opt_c);
				if (changed) {
					layer.content_dirty = true;
					out_content_dirty = true;
				}
				return changed;
			}
		}
		return false;
	case PropertyId::StrokeWidth:
		if (layer.type == LayerType::Svg) {
			if (const auto *d = std::get_if<double>(&value)) {
				if (std::isfinite(*d) && *d >= 0.0) {
					const std::optional<double> opt_w = *d;
					const bool changed = is_animated ? layer.props.stroke_width.set_animated(opt_w)
									 : layer.props.stroke_width.set_base(opt_w);
					if (changed) {
						layer.content_dirty = true;
						out_content_dirty = true;
					}
					return changed;
				}
			}
		}
		return false;
	case PropertyId::Text:
		if (layer.type == LayerType::Text) {
			if (const auto *s = std::get_if<std::string>(&value)) {
				const bool changed = is_animated ? layer.props.text.set_animated(*s)
								 : layer.props.text.set_base(*s);
				if (changed) {
					layer.content_dirty = true;
					out_content_dirty = true;
				}
				return changed;
			}
		}
		return false;
	case PropertyId::Color:
		if (layer.type == LayerType::Text) {
			if (const auto *c = std::get_if<Color>(&value)) {
				const bool changed = is_animated ? layer.props.color.set_animated(*c)
								 : layer.props.color.set_base(*c);
				if (changed) {
					layer.content_dirty = true;
					out_content_dirty = true;
				}
				return changed;
			}
		}
		return false;
	case PropertyId::Size:
		if (layer.type == LayerType::Text) {
			if (const auto *d = std::get_if<double>(&value)) {
				if (std::isfinite(*d) && *d > 0.0) {
					const bool changed = is_animated ? layer.props.size.set_animated(*d)
									 : layer.props.size.set_base(*d);
					if (changed) {
						layer.content_dirty = true;
						out_content_dirty = true;
					}
					return changed;
				}
			}
		}
		return false;
	case PropertyId::Src:
		if (layer.type == LayerType::Image) {
			if (const auto *s = std::get_if<std::string>(&value)) {
				const bool changed = is_animated ? layer.props.src.set_animated(*s)
								 : layer.props.src.set_base(*s);
				if (changed) {
					layer.content_dirty = true;
					out_content_dirty = true;
				}
				return changed;
			}
		}
		return false;
	case PropertyId::Invalid:
		return false;
	}
	return false;
}

PropertyValue read_layer_prop_value(const SceneLayer &layer, PropertyId prop_id, bool read_base)
{
	auto read_prop = [read_base](const auto &ap) -> const auto & {
		return read_base ? ap.base : ap.effective();
	};
	switch (prop_id) {
	case PropertyId::X:
		return read_prop(layer.props.x);
	case PropertyId::Y:
		return read_prop(layer.props.y);
	case PropertyId::Scale:
		return read_prop(layer.props.scale);
	case PropertyId::ScaleX:
		return read_prop(layer.props.scale_x);
	case PropertyId::ScaleY:
		return read_prop(layer.props.scale_y);
	case PropertyId::Rotation:
		return read_prop(layer.props.rotation);
	case PropertyId::Opacity:
		return read_prop(layer.props.opacity);
	case PropertyId::Visible:
		return read_prop(layer.props.visible);
	case PropertyId::Fill:
		return read_prop(layer.props.fill).value_or(Color{0, 0, 0, 255});
	case PropertyId::Stroke:
		return read_prop(layer.props.stroke).value_or(Color{0, 0, 0, 255});
	case PropertyId::StrokeWidth:
		return read_prop(layer.props.stroke_width).value_or(0.0);
	case PropertyId::Text:
		return read_prop(layer.props.text);
	case PropertyId::Color:
		return read_prop(layer.props.color);
	case PropertyId::Size:
		return read_prop(layer.props.size);
	case PropertyId::Src:
		return read_prop(layer.props.src);
	case PropertyId::Invalid:
		return 0.0;
	}
	return 0.0;
}

} // namespace

Scene Scene::from_template(const LoadedTemplate &tpl, bool apply_initial_state)
{
	Scene scene;
	const Manifest &manifest = tpl.manifest;
	const SvgInspectionResult &svg = tpl.svg_info;

	scene.canvas_ = manifest.canvas;
	for (const auto &kv : manifest.states) {
		scene.states_.emplace(kv.first, kv.second);
	}
	for (const auto &kv : manifest.vars) {
		scene.vars_.emplace(kv.first, kv.second);
	}

	// Build SVG id -> order rank map so layers are sorted in exact SVG z-order
	std::unordered_map<std::string, std::size_t> svg_id_order;
	svg_id_order.reserve(svg.ordered_ids.size());
	for (std::size_t i = 0; i < svg.ordered_ids.size(); ++i) {
		svg_id_order.emplace(svg.ordered_ids[i], i);
	}

	struct OrderedLayerRef {
		std::string name;
		std::size_t svg_rank;
		std::size_t decl_rank;
	};

	std::vector<OrderedLayerRef> sorted_refs;
	sorted_refs.reserve(manifest.layer_declaration_order.size());
	for (std::size_t i = 0; i < manifest.layer_declaration_order.size(); ++i) {
		const std::string &lname = manifest.layer_declaration_order[i];
		const LayerDef &ldef = manifest.layers.at(lname);
		auto it = svg_id_order.find(ldef.id);
		const std::size_t rank = (it != svg_id_order.end()) ? it->second
								    : (std::numeric_limits<std::size_t>::max() / 2 + i);
		sorted_refs.push_back(OrderedLayerRef{lname, rank, i});
	}

	std::sort(sorted_refs.begin(), sorted_refs.end(), [](const OrderedLayerRef &a, const OrderedLayerRef &b) {
		if (a.svg_rank != b.svg_rank) {
			return a.svg_rank < b.svg_rank;
		}
		return a.decl_rank < b.decl_rank;
	});

	std::unordered_map<std::string, std::size_t> svg_id_to_layer_idx;
	scene.layers_.reserve(sorted_refs.size());

	for (std::size_t idx = 0; idx < sorted_refs.size(); ++idx) {
		const LayerDef &ldef = manifest.layers.at(sorted_refs[idx].name);
		SceneLayer layer;
		layer.index = idx;
		layer.name = ldef.name;
		layer.type = ldef.type;
		layer.role = ldef.role;
		layer.svg_id = ldef.id;
		layer.origin = ldef.origin;
		layer.mask_mode = ldef.mask_mode;

		// Text config
		layer.font = ldef.font;
		layer.weight = ldef.weight;
		layer.italic = ldef.italic;
		layer.min_size = ldef.min_size;
		layer.align = ldef.align;
		layer.valign = ldef.valign;
		layer.overflow = ldef.overflow;
		layer.max_lines = ldef.max_lines;
		layer.line_height = ldef.line_height;
		layer.letter_spacing = ldef.letter_spacing;
		layer.uppercase = ldef.uppercase;
		if (ldef.clock_format.has_value()) {
			layer.clock_format = *ldef.clock_format;
			scene.has_clock_layers_ = true;
		}

		// Image config
		layer.fit = ldef.fit;

		// Initial base properties from LayerDef
		layer.props.opacity = AnimatableProperty<double>(ldef.opacity);
		layer.props.visible = AnimatableProperty<bool>(ldef.visible);
		layer.props.fill = AnimatableProperty<std::optional<Color>>(ldef.fill);
		layer.props.stroke = AnimatableProperty<std::optional<Color>>(ldef.stroke);
		layer.props.stroke_width = AnimatableProperty<std::optional<double>>(ldef.stroke_width);
		layer.props.text = AnimatableProperty<std::string>(ldef.text);
		layer.props.color = AnimatableProperty<Color>(ldef.color);
		layer.props.size = AnimatableProperty<double>(ldef.size);
		layer.props.src = AnimatableProperty<std::string>(ldef.src);

		// Initial rest bbox from SVG element attributes if available
		auto elem_it = svg.elements_by_id.find(ldef.id);
		if (elem_it != svg.elements_by_id.end()) {
			const SvgElementInfo &info = elem_it->second;
			layer.rest_bbox.x = info.x.value_or(0.0);
			layer.rest_bbox.y = info.y.value_or(0.0);
			layer.rest_bbox.width = info.width.value_or(0.0);
			layer.rest_bbox.height = info.height.value_or(0.0);
		}

		scene.name_to_index_.emplace(layer.name, idx);
		if (!layer.svg_id.empty()) {
			svg_id_to_layer_idx.emplace(layer.svg_id, idx);
		}
		scene.layers_.push_back(std::move(layer));
	}

	// Resolve parent-child hierarchy from SVG nesting and mask layer indices
	for (std::size_t idx = 0; idx < scene.layers_.size(); ++idx) {
		SceneLayer &layer = scene.layers_[idx];
		const LayerDef &ldef = manifest.layers.at(layer.name);

		if (ldef.mask.has_value()) {
			auto m_it = scene.name_to_index_.find(*ldef.mask);
			if (m_it != scene.name_to_index_.end()) {
				layer.mask_layer_index = m_it->second;
			}
		}

		auto elem_it = svg.elements_by_id.find(layer.svg_id);
		if (elem_it != svg.elements_by_id.end()) {
			const auto &ancestors = elem_it->second.ancestor_ids;
			// Search from innermost ancestor to outermost
			for (auto it = ancestors.rbegin(); it != ancestors.rend(); ++it) {
				auto p_it = svg_id_to_layer_idx.find(*it);
				if (p_it != svg_id_to_layer_idx.end() && p_it->second != idx) {
					layer.parent_index = p_it->second;
					scene.layers_[p_it->second].children_indices.push_back(idx);
					break;
				}
			}
		}
	}

	// Compute hybrid effective_raster_scale per layer (in parent-first order)
	for (std::size_t idx = 0; idx < scene.layers_.size(); ++idx) {
		SceneLayer &layer = scene.layers_[idx];
		const LayerDef &ldef = manifest.layers.at(layer.name);

		if (ldef.raster_scale.has_value()) {
			layer.effective_raster_scale =
				std::clamp(*ldef.raster_scale, kMinManualRasterScale, kMaxRasterScale);
		} else {
			double auto_scale = detect_layer_auto_scale(manifest, layer.name);
			if (layer.parent_index.has_value()) {
				const double parent_scale = scene.layers_[*layer.parent_index].effective_raster_scale;
				auto_scale =
					std::clamp(auto_scale * parent_scale, kMinAutoRasterScale, kMaxRasterScale);
			}
			layer.effective_raster_scale = auto_scale;
		}
	}

	// Initialize control values from panel definition
	if (manifest.panel.has_value()) {
		for (const auto &sec : manifest.panel->sections) {
			for (const auto &ctrl : sec.controls) {
				if (ctrl.key.empty()) {
					continue;
				}
				if (ctrl.default_value.has_value()) {
					scene.control_values_[ctrl.key] = *ctrl.default_value;
				} else if (!ctrl.binds.empty()) {
					auto cur = scene.get_property_effective(ctrl.binds.front());
					if (cur.is_ok()) {
						scene.control_values_[ctrl.key] = cur.value();
					}
				}
			}
		}
	}

	if (apply_initial_state && manifest.initial_state.has_value()) {
		scene.apply_state(*manifest.initial_state);
	}

	// All layers start dirty so the initial render rasterizes them once
	for (auto &layer : scene.layers_) {
		layer.content_dirty = true;
	}
	scene.any_layer_dirty_ = !scene.layers_.empty();
	scene.transforms_dirty_ = true;

	scene.evaluate_transforms();
	return scene;
}

const PropertyValue *Scene::find_control_value(std::string_view key) const noexcept
{
	auto it = control_values_.find(key);
	return (it != control_values_.end()) ? &it->second : nullptr;
}

void Scene::set_control_value(std::string_view key, PropertyValue value)
{
	auto it = control_values_.find(key);
	if (it != control_values_.end()) {
		it->second = std::move(value);
	} else {
		control_values_.emplace(std::string(key), std::move(value));
	}
}

const PropertyValue *Scene::get_var(std::string_view name) const noexcept
{
	auto it = vars_.find(name);
	return (it != vars_.end()) ? &it->second : nullptr;
}

bool Scene::set_var(std::string_view name, PropertyValue value)
{
	auto it = vars_.find(name);
	if (it == vars_.end()) {
		return false;
	}
	if (it->second == value) {
		return false;
	}
	it->second = std::move(value);
	return true;
}

const SceneLayer *Scene::find_layer(std::string_view name) const noexcept
{
	auto it = name_to_index_.find(name);
	if (it == name_to_index_.end()) {
		return nullptr;
	}
	return &layers_[it->second];
}

SceneLayer *Scene::find_layer(std::string_view name) noexcept
{
	auto it = name_to_index_.find(name);
	if (it == name_to_index_.end()) {
		return nullptr;
	}
	return &layers_[it->second];
}

std::optional<std::size_t> Scene::find_layer_index(std::string_view name) const noexcept
{
	auto it = name_to_index_.find(name);
	if (it == name_to_index_.end()) {
		return std::nullopt;
	}
	return it->second;
}

void Scene::set_layer_rest_bbox(std::size_t layer_index, const Rect2D &bbox, bool evaluate_now)
{
	if (layer_index >= layers_.size()) {
		return;
	}
	layers_[layer_index].rest_bbox = bbox;
	transforms_dirty_ = true;
	if (evaluate_now) {
		evaluate_transforms();
	}
}

void Scene::set_layer_measured_text_width(std::size_t layer_index, double width) noexcept
{
	if (layer_index >= layers_.size()) {
		return;
	}
	const double clamped_w = std::max(0.0, width);
	if (std::abs(layers_[layer_index].measured_text_width - clamped_w) > 1e-4) {
		layers_[layer_index].measured_text_width = clamped_w;
		transforms_dirty_ = true;
	}
}

bool Scene::set_layer_clock_text_if_changed(std::size_t layer_index, std::string_view text)
{
	if (layer_index >= layers_.size()) {
		return false;
	}
	SceneLayer &layer = layers_[layer_index];
	if (layer.type != LayerType::Text || layer.props.text.base == text) {
		return false;
	}
	layer.props.text.base.assign(text.data(), text.size());
	if (!layer.props.text.animated.has_value()) {
		layer.content_dirty = true;
		any_layer_dirty_ = true;
	}
	return true;
}

Result<void> Scene::set_layer_property_base(std::string_view layer_name, std::string_view prop_name,
					    const PropertyValue &value)
{
	SceneLayer *layer = find_layer(layer_name);
	if (!layer) {
		return Result<void>::err(Error{"NXG-R001", "layer '" + std::string(layer_name) + "' does not exist"});
	}
	return apply_property_mutation(*layer, prop_name, value, false, transforms_dirty_, any_layer_dirty_);
}

Result<void> Scene::set_property_base(std::string_view path, const PropertyValue &value)
{
	std::string_view layer_name;
	std::string_view prop_name;
	if (!split_layer_prop_path(path, layer_name, prop_name)) {
		return Result<void>::err(Error{"NXG-R001", "invalid property path '" + std::string(path) + "'"});
	}
	return set_layer_property_base(layer_name, prop_name, value);
}

Result<void> Scene::set_layer_property_animated(std::string_view layer_name, std::string_view prop_name,
						const PropertyValue &value)
{
	SceneLayer *layer = find_layer(layer_name);
	if (!layer) {
		return Result<void>::err(Error{"NXG-R001", "layer '" + std::string(layer_name) + "' does not exist"});
	}
	return apply_property_mutation(*layer, prop_name, value, true, transforms_dirty_, any_layer_dirty_);
}

Result<void> Scene::clear_layer_property_animated(std::string_view layer_name, std::string_view prop_name)
{
	SceneLayer *layer = find_layer(layer_name);
	if (!layer) {
		return Result<void>::err(Error{"NXG-R001", "layer '" + std::string(layer_name) + "' does not exist"});
	}

	const PropertyId pid = parse_property_id(prop_name);
	if (pid == PropertyId::Invalid || !get_layer_property_kind(layer->type, prop_name).has_value()) {
		return Result<void>::err(Error{"NXG-R001", "property '" + std::string(prop_name) +
								   "' does not exist on layer '" + layer->name + "'"});
	}
	clear_layer_property_animated_fast(layer->index, pid);
	return Result<void>::ok();
}

bool Scene::set_layer_property_animated_fast(std::size_t layer_index, PropertyId prop_id, const PropertyValue &value)
{
	if (layer_index >= layers_.size()) {
		return false;
	}
	return apply_fast_mutation(layers_[layer_index], prop_id, value, true, transforms_dirty_, any_layer_dirty_);
}

bool Scene::set_layer_property_base_fast(std::size_t layer_index, PropertyId prop_id, const PropertyValue &value)
{
	if (layer_index >= layers_.size()) {
		return false;
	}
	return apply_fast_mutation(layers_[layer_index], prop_id, value, false, transforms_dirty_, any_layer_dirty_);
}

bool Scene::clear_layer_property_animated_fast(std::size_t layer_index, PropertyId prop_id) noexcept
{
	if (layer_index >= layers_.size()) {
		return false;
	}
	SceneLayer &layer = layers_[layer_index];
	bool changed = false;
	switch (prop_id) {
	case PropertyId::X:
		changed = layer.props.x.clear_animated();
		break;
	case PropertyId::Y:
		changed = layer.props.y.clear_animated();
		break;
	case PropertyId::Scale:
		changed = layer.props.scale.clear_animated();
		break;
	case PropertyId::ScaleX:
		changed = layer.props.scale_x.clear_animated();
		break;
	case PropertyId::ScaleY:
		changed = layer.props.scale_y.clear_animated();
		break;
	case PropertyId::Rotation:
		changed = layer.props.rotation.clear_animated();
		break;
	case PropertyId::Opacity:
		changed = layer.props.opacity.clear_animated();
		break;
	case PropertyId::Visible:
		changed = layer.props.visible.clear_animated();
		break;
	case PropertyId::Fill:
		changed = layer.props.fill.clear_animated();
		break;
	case PropertyId::Stroke:
		changed = layer.props.stroke.clear_animated();
		break;
	case PropertyId::StrokeWidth:
		changed = layer.props.stroke_width.clear_animated();
		break;
	case PropertyId::Text:
		changed = layer.props.text.clear_animated();
		break;
	case PropertyId::Color:
		changed = layer.props.color.clear_animated();
		break;
	case PropertyId::Size:
		changed = layer.props.size.clear_animated();
		break;
	case PropertyId::Src:
		changed = layer.props.src.clear_animated();
		break;
	case PropertyId::Invalid:
		return false;
	}

	if (changed) {
		if (is_content_property(prop_id)) {
			layer.content_dirty = true;
			any_layer_dirty_ = true;
		} else {
			transforms_dirty_ = true;
		}
	}
	return changed;
}

PropertyValue Scene::get_layer_property_effective_fast(std::size_t layer_index, PropertyId prop_id) const
{
	if (layer_index >= layers_.size()) {
		return 0.0;
	}
	return read_layer_prop_value(layers_[layer_index], prop_id, false);
}

PropertyValue Scene::get_layer_property_base_fast(std::size_t layer_index, PropertyId prop_id) const
{
	if (layer_index >= layers_.size()) {
		return 0.0;
	}
	return read_layer_prop_value(layers_[layer_index], prop_id, true);
}

Result<PropertyValue> Scene::get_layer_property_effective(std::string_view layer_name, std::string_view prop_name) const
{
	const SceneLayer *layer = find_layer(layer_name);
	if (!layer) {
		return Result<PropertyValue>::err(
			Error{"NXG-R001", "layer '" + std::string(layer_name) + "' does not exist"});
	}
	if (!get_layer_property_kind(layer->type, prop_name).has_value()) {
		return Result<PropertyValue>::err(Error{"NXG-R001", "property '" + std::string(prop_name) +
									    "' does not exist on layer '" +
									    layer->name + "'"});
	}
	return Result<PropertyValue>::ok(read_layer_prop_value(*layer, parse_property_id(prop_name), false));
}

Result<PropertyValue> Scene::get_layer_property_base(std::string_view layer_name, std::string_view prop_name) const
{
	const SceneLayer *layer = find_layer(layer_name);
	if (!layer) {
		return Result<PropertyValue>::err(
			Error{"NXG-R001", "layer '" + std::string(layer_name) + "' does not exist"});
	}
	if (!get_layer_property_kind(layer->type, prop_name).has_value()) {
		return Result<PropertyValue>::err(Error{"NXG-R001", "property '" + std::string(prop_name) +
									    "' does not exist on layer '" +
									    layer->name + "'"});
	}
	return Result<PropertyValue>::ok(read_layer_prop_value(*layer, parse_property_id(prop_name), true));
}

Result<PropertyValue> Scene::get_property_effective(std::string_view path) const
{
	std::string_view layer_name;
	std::string_view prop_name;
	if (!split_layer_prop_path(path, layer_name, prop_name)) {
		return Result<PropertyValue>::err(
			Error{"NXG-R001", "invalid property path '" + std::string(path) + "'"});
	}
	return get_layer_property_effective(layer_name, prop_name);
}

Result<void> Scene::apply_state(std::string_view state_name)
{
	auto it = states_.find(state_name);
	if (it == states_.end()) {
		return Result<void>::err(Error{"NXG-R003", "state '" + std::string(state_name) + "' does not exist"});
	}

	for (const auto &entry : it->second.entries) {
		std::string_view var_name;
		if (split_var_path(entry.path, var_name)) {
			set_var(var_name, entry.value);
			continue;
		}
		auto res = set_property_base(entry.path, entry.value);
		if (res.is_err()) {
			return res;
		}
	}
	evaluate_transforms();
	return Result<void>::ok();
}

void Scene::mark_all_layers_dirty() noexcept
{
	for (auto &layer : layers_) {
		layer.content_dirty = true;
	}
	any_layer_dirty_ = !layers_.empty();
}

void Scene::mark_text_layers_dirty() noexcept
{
	for (auto &layer : layers_) {
		if (layer.type == LayerType::Text) {
			layer.content_dirty = true;
			any_layer_dirty_ = true;
		}
	}
}

void Scene::evaluate_transforms() noexcept
{
	if (!transforms_dirty_) {
		return;
	}
	for (std::size_t i = 0; i < layers_.size(); ++i) {
		SceneLayer &layer = layers_[i];
		const double dx = layer.props.x.effective();
		const double dy = layer.props.y.effective();
		const double s = layer.props.scale.effective();
		double sx = s * layer.props.scale_x.effective();
		const double sy = s * layer.props.scale_y.effective();
		if (layer.type == LayerType::Text && layer.overflow == TextOverflow::ScaleX &&
		    layer.measured_text_width > 0.0 && layer.rest_bbox.width > 0.0) {
			const double max_sx = layer.rest_bbox.width / layer.measured_text_width;
			if (std::abs(sx) > max_sx) {
				sx = std::copysign(max_sx, sx);
			}
		}
		const double rot = layer.props.rotation.effective();
		const double local_op = std::clamp(layer.props.opacity.effective(), 0.0, 1.0);
		const bool local_vis = layer.props.visible.effective();

		layer.local_matrix = compute_layer_local_matrix(layer.rest_bbox, layer.origin, dx, dy, sx, sy, rot);

		if (layer.parent_index.has_value() && *layer.parent_index < i) {
			const SceneLayer &parent = layers_[*layer.parent_index];
			layer.world_matrix = parent.world_matrix * layer.local_matrix;
			layer.effective_opacity = parent.effective_opacity * local_op;
			layer.effective_visible = parent.effective_visible && local_vis;
		} else {
			layer.world_matrix = layer.local_matrix;
			layer.effective_opacity = local_op;
			layer.effective_visible = local_vis;
		}
	}
	transforms_dirty_ = false;
}

} // namespace naxtv::gc

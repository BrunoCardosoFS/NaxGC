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

#include "modules/gc/render/rasterizer_svg.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <lunasvg.h>
#include <utility>

#include "common/util/safe_path.hpp"

namespace naxtv::gc {

namespace {

bool is_xml_space(char c) noexcept
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

bool is_xml_name_start(char c) noexcept
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == ':';
}

bool is_xml_name_char(char c) noexcept
{
	return is_xml_name_start(c) || (c >= '0' && c <= '9') || c == '-' || c == '.';
}

bool is_definition_tag(std::string_view local_tag) noexcept
{
	return local_tag == "defs" || local_tag == "style" || local_tag == "linearGradient" ||
	       local_tag == "radialGradient" || local_tag == "stop" || local_tag == "clipPath" ||
	       local_tag == "pattern" || local_tag == "mask" || local_tag == "filter" || local_tag == "symbol";
}

bool is_visual_shape_tag(std::string_view local_tag) noexcept
{
	return local_tag == "rect" || local_tag == "path" || local_tag == "circle" || local_tag == "ellipse" ||
	       local_tag == "line" || local_tag == "polyline" || local_tag == "polygon";
}

bool is_blocked_external_href(std::string_view href)
{
	while (!href.empty() && is_xml_space(href.front())) {
		href.remove_prefix(1);
	}
	if (href.empty() || href[0] == '#' || href.rfind("data:", 0) == 0) {
		return false;
	}
	return true;
}

bool iequals_ascii(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) {
		return false;
	}
	for (std::size_t i = 0; i < a.size(); ++i) {
		const char ca = (a[i] >= 'A' && a[i] <= 'Z') ? static_cast<char>(a[i] + ('a' - 'A')) : a[i];
		const char cb = (b[i] >= 'A' && b[i] <= 'Z') ? static_cast<char>(b[i] + ('a' - 'A')) : b[i];
		if (ca != cb) {
			return false;
		}
	}
	return true;
}

std::string_view trim_ascii(std::string_view sv) noexcept
{
	while (!sv.empty() && is_xml_space(sv.front())) {
		sv.remove_prefix(1);
	}
	while (!sv.empty() && is_xml_space(sv.back())) {
		sv.remove_suffix(1);
	}
	return sv;
}

std::string replace_display_none_in_style(std::string_view style)
{
	std::string result;
	result.reserve(style.size() + 8);
	bool first = true;
	while (!style.empty()) {
		const std::size_t semi = style.find(';');
		const std::string_view decl = (semi == std::string_view::npos) ? style : style.substr(0, semi);
		const std::size_t colon = decl.find(':');
		if (!first) {
			result.push_back(';');
		}
		first = false;
		if (colon != std::string_view::npos) {
			const std::string_view prop = trim_ascii(decl.substr(0, colon));
			const std::string_view val = trim_ascii(decl.substr(colon + 1));
			if (iequals_ascii(prop, "display") && iequals_ascii(val, "none")) {
				result.append("display:inline");
			} else {
				result.append(decl);
			}
		} else {
			result.append(decl);
		}
		if (semi == std::string_view::npos) {
			break;
		}
		style.remove_prefix(semi + 1);
	}
	return result;
}

std::string format_rgb_hex(const Color &c)
{
	char buf[8];
	std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", c.r, c.g, c.b);
	return std::string(buf);
}

std::string format_number(double val)
{
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%.4f", val);
	return std::string(buf);
}

struct ParsedAttr {
	std::string name;
	std::string value;
};

struct SvgFilterOptions {
	// If non-empty, only this target element (and its non-layer descendants) is visible.
	std::string target_id;
	std::unordered_set<std::string> target_ancestors;
	const std::unordered_set<std::string> *declared_layer_ids{nullptr};
	const std::unordered_set<std::string> *force_fill_ids{nullptr};

	// If true, hides all declared layers and renders only uncovered static primitives.
	bool implicit_background_mode{false};

	// Optional style overrides for the target element (and its non-layer descendants)
	std::optional<Color> fill_override;
	std::optional<Color> stroke_override;
	std::optional<double> stroke_width_override;
};

/**
 * Rewrites the SVG XML to isolate a single layer (or implicit background),
 * apply fill/stroke/strokeWidth overrides, and strip any external hrefs.
 */
std::string rewrite_svg_document(std::string_view svg_content, const SvgFilterOptions &opts)
{
	std::string out;
	out.reserve(svg_content.size() + 256);

	struct StackEntry {
		std::string local_tag;
		std::string id;
		bool in_defs{false};
		bool in_target{false};
		bool in_hidden_subtree{false};
	};

	std::vector<StackEntry> stack;
	std::size_t pos = 0;
	const std::size_t len = svg_content.size();

	while (pos < len) {
		const std::size_t lt = svg_content.find('<', pos);
		if (lt == std::string_view::npos) {
			out.append(svg_content.substr(pos));
			break;
		}
		if (lt > pos) {
			out.append(svg_content.substr(pos, lt - pos));
		}
		pos = lt;

		if (pos + 1 >= len) {
			out.push_back('<');
			break;
		}

		// Comments, processing instructions, CDATA, DOCTYPE
		if (svg_content.substr(pos, 4) == "<!--") {
			const std::size_t end_c = svg_content.find("-->", pos + 4);
			if (end_c == std::string_view::npos) {
				break;
			}
			pos = end_c + 3;
			continue;
		}
		if (svg_content.substr(pos, 2) == "<?") {
			const std::size_t end_pi = svg_content.find("?>", pos + 2);
			if (end_pi == std::string_view::npos) {
				break;
			}
			out.append(svg_content.substr(pos, end_pi + 2 - pos));
			pos = end_pi + 2;
			continue;
		}
		if (svg_content.substr(pos, 9) == "<![CDATA[") {
			const std::size_t end_cd = svg_content.find("]]>", pos + 9);
			if (end_cd == std::string_view::npos) {
				break;
			}
			out.append(svg_content.substr(pos, end_cd + 3 - pos));
			pos = end_cd + 3;
			continue;
		}
		if (svg_content.substr(pos, 2) == "<!") {
			const std::size_t end_dt = svg_content.find('>', pos + 2);
			if (end_dt == std::string_view::npos) {
				break;
			}
			out.append(svg_content.substr(pos, end_dt + 1 - pos));
			pos = end_dt + 1;
			continue;
		}

		// Closing tag </tag>
		if (svg_content[pos + 1] == '/') {
			const std::size_t close_gt = svg_content.find('>', pos + 2);
			if (close_gt == std::string_view::npos) {
				break;
			}
			out.append(svg_content.substr(pos, close_gt + 1 - pos));
			pos = close_gt + 1;
			if (!stack.empty()) {
				stack.pop_back();
			}
			continue;
		}

		// Opening tag
		std::size_t cur = pos + 1;
		while (cur < len && is_xml_name_char(svg_content[cur])) {
			++cur;
		}
		const std::string tag_name(svg_content.substr(pos + 1, cur - (pos + 1)));
		const std::size_t colon = tag_name.find(':');
		const std::string local_tag = (colon == std::string::npos) ? tag_name : tag_name.substr(colon + 1);

		std::vector<ParsedAttr> attrs;
		bool self_closing = false;

		while (cur < len) {
			while (cur < len && is_xml_space(svg_content[cur])) {
				++cur;
			}
			if (cur >= len) {
				break;
			}
			if (svg_content[cur] == '>') {
				++cur;
				break;
			}
			if (svg_content.substr(cur, 2) == "/>") {
				self_closing = true;
				cur += 2;
				break;
			}
			const std::size_t a_start = cur;
			while (cur < len && is_xml_name_char(svg_content[cur])) {
				++cur;
			}
			if (cur == a_start) {
				++cur;
				continue;
			}
			const std::string a_name(svg_content.substr(a_start, cur - a_start));
			while (cur < len && is_xml_space(svg_content[cur])) {
				++cur;
			}
			if (cur >= len || svg_content[cur] != '=') {
				continue;
			}
			++cur;
			while (cur < len && is_xml_space(svg_content[cur])) {
				++cur;
			}
			if (cur >= len || (svg_content[cur] != '"' && svg_content[cur] != '\'')) {
				continue;
			}
			const char quote = svg_content[cur++];
			const std::size_t v_start = cur;
			const std::size_t v_end = svg_content.find(quote, v_start);
			if (v_end == std::string_view::npos) {
				cur = len;
				break;
			}
			attrs.push_back(ParsedAttr{a_name, std::string(svg_content.substr(v_start, v_end - v_start))});
			cur = v_end + 1;
		}
		pos = cur;

		std::string elem_id;
		std::string orig_fill;
		std::string orig_stroke;
		for (const auto &attr : attrs) {
			if (attr.name == "id") {
				elem_id = attr.value;
			} else if (attr.name == "fill") {
				orig_fill = attr.value;
			} else if (attr.name == "stroke") {
				orig_stroke = attr.value;
			}
		}

		const bool parent_in_defs = !stack.empty() && stack.back().in_defs;
		const bool parent_in_target = !stack.empty() && stack.back().in_target;
		const bool parent_hidden = !stack.empty() && stack.back().in_hidden_subtree;

		const bool is_defs = parent_in_defs || is_definition_tag(local_tag);
		const bool is_target_self = (!opts.target_id.empty() && elem_id == opts.target_id);
		const bool is_target_ancestor = (!elem_id.empty() && opts.target_ancestors.count(elem_id) > 0);
		const bool is_other_declared_layer = (!is_target_self && !is_target_ancestor && !elem_id.empty() &&
						      opts.declared_layer_ids != nullptr &&
						      opts.declared_layer_ids->count(elem_id) > 0);

		const bool in_target = is_target_self || (parent_in_target && !is_other_declared_layer);

		bool hide_element = parent_hidden;
		if (!hide_element && local_tag != "svg" && !is_defs) {
			if (opts.implicit_background_mode) {
				if (opts.declared_layer_ids != nullptr && !elem_id.empty() &&
				    opts.declared_layer_ids->count(elem_id) > 0) {
					hide_element = true;
				}
			} else if (!opts.target_id.empty()) {
				if (is_other_declared_layer) {
					hide_element = true;
				} else if (!in_target && !is_target_ancestor) {
					hide_element = true;
				}
			}
		}

		auto set_or_replace_attr = [&](const std::string &name, const std::string &val) {
			for (auto &a : attrs) {
				if (a.name == name) {
					a.value = val;
					return;
				}
			}
			attrs.push_back(ParsedAttr{name, val});
		};

		// Remove blocked external hrefs
		attrs.erase(std::remove_if(attrs.begin(), attrs.end(),
					   [](const ParsedAttr &a) {
						   if (a.name == "href" || a.name == "xlink:href") {
							   return is_blocked_external_href(a.value);
						   }
						   return false;
					   }),
			    attrs.end());

		if (hide_element) {
			set_or_replace_attr("display", "none");
		} else {
			const bool force_visible = !opts.implicit_background_mode &&
						   (is_target_self || is_target_ancestor ||
						    (!elem_id.empty() && opts.declared_layer_ids != nullptr &&
						     opts.declared_layer_ids->count(elem_id) > 0));
			if (force_visible) {
				attrs.erase(std::remove_if(attrs.begin(), attrs.end(),
							   [](const ParsedAttr &a) {
								   return a.name == "display" &&
									  iequals_ascii(trim_ascii(a.value), "none");
							   }),
					    attrs.end());
				for (auto &a : attrs) {
					if (a.name == "style") {
						a.value = replace_display_none_in_style(a.value);
					}
				}
			}

			if (opts.force_fill_ids != nullptr && !elem_id.empty() &&
			    opts.force_fill_ids->count(elem_id) > 0) {
				set_or_replace_attr("fill", "#ffffff");
			} else if (in_target && is_visual_shape_tag(local_tag)) {
				const bool apply_fill = opts.fill_override.has_value() &&
							(is_target_self || orig_fill != "none");
				if (apply_fill) {
					set_or_replace_attr("fill", format_rgb_hex(*opts.fill_override));
					if (opts.fill_override->a < 255) {
						set_or_replace_attr(
							"fill-opacity",
							format_number(static_cast<double>(opts.fill_override->a) /
								      255.0));
					}
				}

				const bool apply_stroke =
					opts.stroke_override.has_value() &&
					(is_target_self || (!orig_stroke.empty() && orig_stroke != "none"));
				if (apply_stroke) {
					set_or_replace_attr("stroke", format_rgb_hex(*opts.stroke_override));
					if (opts.stroke_override->a < 255) {
						set_or_replace_attr(
							"stroke-opacity",
							format_number(static_cast<double>(opts.stroke_override->a) /
								      255.0));
					}
				}

				const bool apply_sw =
					opts.stroke_width_override.has_value() &&
					(is_target_self || (!orig_stroke.empty() && orig_stroke != "none"));
				if (apply_sw) {
					set_or_replace_attr("stroke-width", format_number(*opts.stroke_width_override));
				}
			}
		}

		out.push_back('<');
		out.append(tag_name);
		for (const auto &a : attrs) {
			out.push_back(' ');
			out.append(a.name);
			out.append("=\"");
			out.append(a.value);
			out.push_back('"');
		}
		if (self_closing) {
			out.append("/>");
		} else {
			out.push_back('>');
			stack.push_back(StackEntry{local_tag, elem_id, is_defs, in_target, hide_element});
		}
	}

	return out;
}

} // namespace

PreparedSvgData::~PreparedSvgData() = default;

SvgRasterizer::SvgRasterizer(const LoadedTemplate &tpl) : data_(prepare(tpl)) {}

SvgRasterizer::SvgRasterizer(std::shared_ptr<PreparedSvgData> prepared) : data_(std::move(prepared)) {}

std::shared_ptr<PreparedSvgData> SvgRasterizer::prepare(const LoadedTemplate &tpl)
{
	auto data = std::make_shared<PreparedSvgData>();
	data->canvas_width = tpl.manifest.canvas.width;
	data->canvas_height = tpl.manifest.canvas.height;
	data->svg_content = tpl.svg_content;
	data->svg_info = tpl.svg_info;

	for (const auto &kv : tpl.manifest.layers) {
		const LayerDef &ldef = kv.second;
		if (!ldef.id.empty()) {
			data->declared_layer_svg_ids.insert(ldef.id);
			if (ldef.type == LayerType::Text || ldef.type == LayerType::Image) {
				data->text_or_image_frame_svg_ids.insert(ldef.id);
			}
		}
	}

	// Check if any visual primitive is uncovered (NXG-W001 implicit static background)
	for (const auto &prim : data->svg_info.visual_primitives) {
		bool covered = (!prim.id.empty() && data->declared_layer_svg_ids.count(prim.id) > 0);
		if (!covered) {
			for (const std::string &anc : prim.ancestor_ids) {
				if (data->declared_layer_svg_ids.count(anc) > 0) {
					covered = true;
					break;
				}
			}
		}
		if (!covered) {
			data->has_implicit_background = true;
			break;
		}
	}

	// Probe bounding boxes of all declared layers in canvas coordinates.
	SvgFilterOptions probe_opts;
	probe_opts.declared_layer_ids = &data->declared_layer_svg_ids;
	probe_opts.force_fill_ids = &data->text_or_image_frame_svg_ids;
	const std::string probe_svg = rewrite_svg_document(data->svg_content, probe_opts);

	auto probe_doc = lunasvg::Document::loadFromData(probe_svg.data(), probe_svg.size());
	data->doc_width = (probe_doc && probe_doc->width() > 0.0) ? probe_doc->width()
								  : static_cast<double>(data->canvas_width);
	data->doc_height = (probe_doc && probe_doc->height() > 0.0) ? probe_doc->height()
								    : static_cast<double>(data->canvas_height);
	const double sx = static_cast<double>(data->canvas_width) / data->doc_width;
	const double sy = static_cast<double>(data->canvas_height) / data->doc_height;

	for (const auto &kv : tpl.manifest.layers) {
		const LayerDef &ldef = kv.second;
		if (ldef.id.empty()) {
			continue;
		}

		Rect2D bbox{};
		if (ldef.type == LayerType::Svg &&
		    data->cached_layer_docs.find(ldef.id) == data->cached_layer_docs.end()) {
			SvgFilterOptions iso_opts;
			iso_opts.target_id = ldef.id;
			auto elem_it = data->svg_info.elements_by_id.find(ldef.id);
			if (elem_it != data->svg_info.elements_by_id.end()) {
				iso_opts.target_ancestors.insert(elem_it->second.ancestor_ids.begin(),
								 elem_it->second.ancestor_ids.end());
			}
			iso_opts.declared_layer_ids = &data->declared_layer_svg_ids;
			std::string iso_svg = rewrite_svg_document(data->svg_content, iso_opts);
			auto iso_doc = lunasvg::Document::loadFromData(iso_svg.data(), iso_svg.size());
			if (iso_doc) {
				auto elem = iso_doc->getElementById(ldef.id);
				if (!elem.isNull()) {
					const lunasvg::Box b = elem.getBBox().transformed(elem.getAbsoluteTransform());
					if (b.w > 0.0 && b.h > 0.0) {
						bbox = Rect2D{b.x * sx, b.y * sy, b.w * sx, b.h * sy};
					}

					CachedLayerSvgDoc cached;
					if (elem_it != data->svg_info.elements_by_id.end()) {
						cached.is_direct_shape = is_visual_shape_tag(elem_it->second.tag);
					}
					cached.orig_fill = elem.getAttribute("fill");
					cached.orig_stroke = elem.getAttribute("stroke");
					cached.orig_stroke_width = elem.getAttribute("stroke-width");
					cached.doc = std::move(iso_doc);
					cached.isolated_svg = std::move(iso_svg);
					data->cached_layer_docs.emplace(ldef.id, std::move(cached));
				}
			}
		}

		if (bbox.is_empty() && probe_doc) {
			auto elem = probe_doc->getElementById(ldef.id);
			if (!elem.isNull()) {
				const lunasvg::Box b = elem.getBBox().transformed(elem.getAbsoluteTransform());
				if (b.w > 0.0 && b.h > 0.0) {
					bbox = Rect2D{b.x * sx, b.y * sy, b.w * sx, b.h * sy};
				}
			}
		}

		if (bbox.is_empty()) {
			auto elem_it = data->svg_info.elements_by_id.find(ldef.id);
			if (elem_it != data->svg_info.elements_by_id.end()) {
				const SvgElementInfo &info = elem_it->second;
				bbox = Rect2D{
					info.x.value_or(0.0) * sx,
					info.y.value_or(0.0) * sy,
					info.width.value_or(0.0) * sx,
					info.height.value_or(0.0) * sy,
				};
			}
		}

		if (!bbox.is_empty()) {
			data->computed_bboxes_by_svg_id.emplace(ldef.id, bbox);
		}
	}

	if (data->has_implicit_background) {
		SvgFilterOptions bg_opts;
		bg_opts.declared_layer_ids = &data->declared_layer_svg_ids;
		bg_opts.implicit_background_mode = true;
		const std::string bg_svg = rewrite_svg_document(data->svg_content, bg_opts);
		data->implicit_bg_doc = lunasvg::Document::loadFromData(bg_svg.data(), bg_svg.size());
	}

	return data;
}

void SvgRasterizer::populate_scene_rest_bboxes(Scene &scene) const
{
	if (!data_) {
		return;
	}
	for (std::size_t i = 0; i < scene.layers().size(); ++i) {
		const SceneLayer &layer = scene.layers()[i];
		auto it = data_->computed_bboxes_by_svg_id.find(layer.svg_id);
		if (it != data_->computed_bboxes_by_svg_id.end()) {
			scene.set_layer_rest_bbox(i, it->second, false);
		}
	}
	scene.evaluate_transforms();
}

RasterizedBitmap SvgRasterizer::rasterize_layer(const SceneLayer &layer, double canvas_scale_x,
						double canvas_scale_y) const
{
	RasterizedBitmap out;
	if (!data_ || layer.type != LayerType::Svg || layer.svg_id.empty()) {
		return out;
	}

	const std::optional<Color> req_fill = layer.props.fill.effective();
	const std::optional<Color> req_stroke = layer.props.stroke.effective();
	const std::optional<double> req_sw = layer.props.stroke_width.effective();

	lunasvg::Document *doc_ptr = nullptr;
	std::unique_ptr<lunasvg::Document> temp_doc;

	auto cache_it = data_->cached_layer_docs.find(layer.svg_id);
	if (cache_it != data_->cached_layer_docs.end() && cache_it->second.doc) {
		CachedLayerSvgDoc &cached = cache_it->second;
		const bool overrides_changed =
			!cached.has_applied_overrides
				? (req_fill.has_value() || req_stroke.has_value() || req_sw.has_value())
				: (cached.last_fill != req_fill || cached.last_stroke != req_stroke ||
				   cached.last_stroke_width != req_sw);

		if (overrides_changed) {
			if (cached.is_direct_shape) {
				auto elem = cached.doc->getElementById(layer.svg_id);
				if (!elem.isNull()) {
					if (req_fill.has_value()) {
						elem.setAttribute("fill", format_rgb_hex(*req_fill));
						if (req_fill->a < 255) {
							elem.setAttribute(
								"fill-opacity",
								format_number(static_cast<double>(req_fill->a) /
									      255.0));
						} else {
							elem.removeAttribute("fill-opacity");
						}
					} else if (!cached.orig_fill.empty()) {
						elem.setAttribute("fill", cached.orig_fill);
						elem.removeAttribute("fill-opacity");
					} else {
						elem.removeAttribute("fill");
						elem.removeAttribute("fill-opacity");
					}

					if (req_stroke.has_value()) {
						elem.setAttribute("stroke", format_rgb_hex(*req_stroke));
						if (req_stroke->a < 255) {
							elem.setAttribute(
								"stroke-opacity",
								format_number(static_cast<double>(req_stroke->a) /
									      255.0));
						} else {
							elem.removeAttribute("stroke-opacity");
						}
					} else if (!cached.orig_stroke.empty()) {
						elem.setAttribute("stroke", cached.orig_stroke);
						elem.removeAttribute("stroke-opacity");
					} else {
						elem.removeAttribute("stroke");
						elem.removeAttribute("stroke-opacity");
					}

					if (req_sw.has_value()) {
						elem.setAttribute("stroke-width", format_number(*req_sw));
					} else if (!cached.orig_stroke_width.empty()) {
						elem.setAttribute("stroke-width", cached.orig_stroke_width);
					} else {
						elem.removeAttribute("stroke-width");
					}

					cached.doc->updateLayout();
				}
			} else {
				SvgFilterOptions opts;
				opts.target_id = layer.svg_id;
				auto elem_it = data_->svg_info.elements_by_id.find(layer.svg_id);
				if (elem_it != data_->svg_info.elements_by_id.end()) {
					opts.target_ancestors.insert(elem_it->second.ancestor_ids.begin(),
								     elem_it->second.ancestor_ids.end());
				}
				opts.declared_layer_ids = &data_->declared_layer_svg_ids;
				opts.fill_override = req_fill;
				opts.stroke_override = req_stroke;
				opts.stroke_width_override = req_sw;
				const std::string rewritten = rewrite_svg_document(data_->svg_content, opts);
				auto rebuilt = lunasvg::Document::loadFromData(rewritten.data(), rewritten.size());
				if (rebuilt) {
					cached.doc = std::move(rebuilt);
				}
			}
			cached.has_applied_overrides =
				(req_fill.has_value() || req_stroke.has_value() || req_sw.has_value());
			cached.last_fill = req_fill;
			cached.last_stroke = req_stroke;
			cached.last_stroke_width = req_sw;
		}
		doc_ptr = cached.doc.get();
	}

	if (!doc_ptr) {
		SvgFilterOptions opts;
		opts.target_id = layer.svg_id;
		auto elem_it = data_->svg_info.elements_by_id.find(layer.svg_id);
		if (elem_it != data_->svg_info.elements_by_id.end()) {
			opts.target_ancestors.insert(elem_it->second.ancestor_ids.begin(),
						     elem_it->second.ancestor_ids.end());
		}
		opts.declared_layer_ids = &data_->declared_layer_svg_ids;
		opts.fill_override = req_fill;
		opts.stroke_override = req_stroke;
		opts.stroke_width_override = req_sw;

		const std::string isolated_svg = rewrite_svg_document(data_->svg_content, opts);
		temp_doc = lunasvg::Document::loadFromData(isolated_svg.data(), isolated_svg.size());
		doc_ptr = temp_doc.get();
	}

	if (!doc_ptr || doc_ptr->width() <= 0.0 || doc_ptr->height() <= 0.0) {
		return out;
	}

	auto elem = doc_ptr->getElementById(layer.svg_id);
	if (elem.isNull()) {
		return out;
	}

	const lunasvg::Box raw_box = elem.getBBox().transformed(elem.getAbsoluteTransform());
	if (raw_box.w <= 0.0 || raw_box.h <= 0.0) {
		return out;
	}

	const double svg_to_canvas_x = static_cast<double>(data_->canvas_width) / doc_ptr->width();
	const double svg_to_canvas_y = static_cast<double>(data_->canvas_height) / doc_ptr->height();

	const double cx = raw_box.x * svg_to_canvas_x;
	const double cy = raw_box.y * svg_to_canvas_y;
	const double cw = raw_box.w * svg_to_canvas_x;
	const double ch = raw_box.h * svg_to_canvas_y;

	// Snap padded rect to integer canvas coordinates so 1:1 renders have zero resampling blur
	const double rx = std::floor(cx - kSvgRasterPaddingPx);
	const double ry = std::floor(cy - kSvgRasterPaddingPx);
	const double rw = std::ceil(cx + cw + kSvgRasterPaddingPx) - rx;
	const double rh = std::ceil(cy + ch + kSvgRasterPaddingPx) - ry;
	if (rw <= 0.0 || rh <= 0.0) {
		return out;
	}

	const double eff_sx = std::max(0.05, canvas_scale_x * layer.effective_raster_scale);
	const double eff_sy = std::max(0.05, canvas_scale_y * layer.effective_raster_scale);

	const uint32_t bmp_w =
		std::clamp(static_cast<uint32_t>(std::lround(rw * eff_sx)), 1u, kMaxLayerTextureDimension);
	const uint32_t bmp_h =
		std::clamp(static_cast<uint32_t>(std::lround(rh * eff_sy)), 1u, kMaxLayerTextureDimension);

	const std::size_t byte_count = static_cast<std::size_t>(bmp_w) * static_cast<std::size_t>(bmp_h) * 4u;
	out.bgra_premultiplied.assign(byte_count, 0);
	lunasvg::Bitmap bitmap(out.bgra_premultiplied.data(), bmp_w, bmp_h, bmp_w * 4u);

	// Map SVG document space into the tight bitmap [0..bmp_w, 0..bmp_h]
	const double pixel_per_canvas_x = static_cast<double>(bmp_w) / rw;
	const double pixel_per_canvas_y = static_cast<double>(bmp_h) / rh;
	const double mat_sx = svg_to_canvas_x * pixel_per_canvas_x;
	const double mat_sy = svg_to_canvas_y * pixel_per_canvas_y;
	const double mat_tx = -rx * pixel_per_canvas_x;
	const double mat_ty = -ry * pixel_per_canvas_y;

	const lunasvg::Matrix matrix(mat_sx, 0.0, 0.0, mat_sy, mat_tx, mat_ty);
	doc_ptr->render(bitmap, matrix);

	out.width = bmp_w;
	out.height = bmp_h;
	out.canvas_rect = Rect2D{rx, ry, rw, rh};
	return out;
}

RasterizedBitmap SvgRasterizer::rasterize_implicit_background(double canvas_scale_x, double canvas_scale_y) const
{
	RasterizedBitmap out;
	if (!data_ || !data_->has_implicit_background || !data_->implicit_bg_doc) {
		return out;
	}

	const lunasvg::Document *doc_ptr = data_->implicit_bg_doc.get();
	if (doc_ptr->width() <= 0.0 || doc_ptr->height() <= 0.0) {
		return out;
	}

	const double cw = static_cast<double>(data_->canvas_width);
	const double ch = static_cast<double>(data_->canvas_height);
	const uint32_t bmp_w = std::clamp(static_cast<uint32_t>(std::lround(cw * std::max(0.05, canvas_scale_x))), 1u,
					  kMaxLayerTextureDimension);
	const uint32_t bmp_h = std::clamp(static_cast<uint32_t>(std::lround(ch * std::max(0.05, canvas_scale_y))), 1u,
					  kMaxLayerTextureDimension);

	const std::size_t byte_count = static_cast<std::size_t>(bmp_w) * static_cast<std::size_t>(bmp_h) * 4u;
	out.bgra_premultiplied.assign(byte_count, 0);
	lunasvg::Bitmap bitmap(out.bgra_premultiplied.data(), bmp_w, bmp_h, bmp_w * 4u);

	const lunasvg::Matrix matrix(static_cast<double>(bmp_w) / doc_ptr->width(), 0.0, 0.0,
				     static_cast<double>(bmp_h) / doc_ptr->height(), 0.0, 0.0);
	doc_ptr->render(bitmap, matrix);

	out.width = bmp_w;
	out.height = bmp_h;
	out.canvas_rect = Rect2D{0.0, 0.0, cw, ch};
	return out;
}

} // namespace naxtv::gc

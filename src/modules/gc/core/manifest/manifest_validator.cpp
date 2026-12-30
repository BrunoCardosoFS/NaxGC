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

#include "modules/gc/core/manifest/manifest_validator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include "modules/gc/core/manifest/json_location.hpp"
#include "modules/gc/core/manifest/manifest_parser.hpp"
#include "modules/gc/core/util/property_path.hpp"
#include "common/util/safe_path.hpp"

namespace naxtv::gc {

namespace {

constexpr int kEngineMajor = 0;
constexpr int kEngineMinor = 1;
constexpr int kEnginePatch = 0;

void add_error(std::vector<Diagnostic> &diags, std::string code, std::string path, std::string msg)
{
	diags.push_back(Diagnostic{DiagnosticSeverity::Error, std::move(code), std::move(path), std::move(msg)});
}

void add_warning(std::vector<Diagnostic> &diags, std::string code, std::string path, std::string msg)
{
	diags.push_back(Diagnostic{DiagnosticSeverity::Warning, std::move(code), std::move(path), std::move(msg)});
}

bool parse_semver_triplet(std::string_view ver, int &major, int &minor, int &patch)
{
	std::string s(ver);
	int consumed = 0;
	if (std::sscanf(s.c_str(), "%d.%d.%d%n", &major, &minor, &patch, &consumed) != 3) {
		return false;
	}
	if (major < 0 || minor < 0 || patch < 0) {
		return false;
	}
	return static_cast<std::size_t>(consumed) == s.size();
}

bool check_requires_naxtv(std::string_view constraint)
{
	while (!constraint.empty() && constraint.front() == ' ') {
		constraint.remove_prefix(1);
	}
	while (!constraint.empty() && constraint.back() == ' ') {
		constraint.remove_suffix(1);
	}

	std::string_view op = "==";
	if (constraint.rfind(">=", 0) == 0) {
		op = ">=";
		constraint.remove_prefix(2);
	} else if (constraint.rfind("<=", 0) == 0) {
		op = "<=";
		constraint.remove_prefix(2);
	} else if (constraint.rfind("==", 0) == 0) {
		op = "==";
		constraint.remove_prefix(2);
	} else if (constraint.rfind("^", 0) == 0) {
		op = ">=";
		constraint.remove_prefix(1);
	} else if (constraint.rfind(">", 0) == 0) {
		op = ">";
		constraint.remove_prefix(1);
	} else if (constraint.rfind("<", 0) == 0) {
		op = "<";
		constraint.remove_prefix(1);
	}

	while (!constraint.empty() && constraint.front() == ' ') {
		constraint.remove_prefix(1);
	}

	int req_maj = 0;
	int req_min = 0;
	int req_pat = 0;
	if (!parse_semver_triplet(constraint, req_maj, req_min, req_pat)) {
		return false;
	}

	const auto cur = std::tie(kEngineMajor, kEngineMinor, kEnginePatch);
	const auto req = std::tie(req_maj, req_min, req_pat);

	if (op == ">=") {
		return cur >= req;
	}
	if (op == "<=") {
		return cur <= req;
	}
	if (op == ">") {
		return cur > req;
	}
	if (op == "<") {
		return cur < req;
	}
	return cur == req;
}

bool coerce_property_value(PropertyValue &val, PropertyValueKind expected)
{
	if (expected == PropertyValueKind::Color) {
		if (std::holds_alternative<Color>(val)) {
			return true;
		}
		if (const auto *str = std::get_if<std::string>(&val)) {
			auto parsed = parse_color(*str);
			if (parsed.is_ok()) {
				val = parsed.value();
				return true;
			}
		}
		return false;
	}
	return get_property_value_kind(val) == expected;
}

bool is_control_type_compatible_with_property(ControlType ctrl_type, PropertyValueKind prop_kind) noexcept
{
	switch (ctrl_type) {
	case ControlType::Text:
		return prop_kind == PropertyValueKind::String;
	case ControlType::Number:
		return prop_kind == PropertyValueKind::Number;
	case ControlType::Toggle:
		return prop_kind == PropertyValueKind::Bool;
	case ControlType::Color:
		return prop_kind == PropertyValueKind::Color;
	case ControlType::Dropdown:
		return true;
	case ControlType::Button:
	case ControlType::Label:
	case ControlType::Separator:
		return false;
	}
	return false;
}

void validate_triggers_graph(const Manifest &manifest, std::vector<Diagnostic> &diags)
{
	// 0 = unvisited, 1 = visiting (on stack), 2 = visited
	std::unordered_map<std::string, int> state;
	std::unordered_map<std::string, std::size_t> max_depth_from;
	std::vector<std::string> stack;
	bool reported_depth_exceeded = false;

	auto dfs = [&](auto &self, const std::string &clip_name) -> std::size_t {
		state[clip_name] = 1;
		stack.push_back(clip_name);

		std::size_t best_child_depth = 0;
		auto c_it = manifest.animations.find(clip_name);
		if (c_it != manifest.animations.end()) {
			for (const auto &trig : c_it->second.triggers) {
				if (trig.play.empty() ||
				    manifest.animations.find(trig.play) == manifest.animations.end()) {
					continue;
				}
				const int target_state = state[trig.play];
				if (target_state == 1) {
					// Reconstruct cycle path
					std::string cycle_str;
					auto start_it = std::find(stack.begin(), stack.end(), trig.play);
					for (auto it = start_it; it != stack.end(); ++it) {
						cycle_str += *it + " -> ";
					}
					cycle_str += trig.play;
					add_error(diags, "NXG-E021", trig.json_path, "trigger cycle: " + cycle_str);
				} else if (target_state == 0) {
					const std::size_t d = 1 + self(self, trig.play);
					if (d > best_child_depth) {
						best_child_depth = d;
					}
				} else {
					const std::size_t d = 1 + max_depth_from[trig.play];
					if (d > best_child_depth) {
						best_child_depth = d;
					}
				}
			}
		}

		stack.pop_back();
		state[clip_name] = 2;
		max_depth_from[clip_name] = best_child_depth;
		return best_child_depth;
	};

	for (const std::string &clip_name : manifest.clip_declaration_order) {
		const ClipDef &clip_def = manifest.animations.at(clip_name);
		if (state[clip_name] == 0) {
			dfs(dfs, clip_name);
		}
		if (!reported_depth_exceeded && max_depth_from[clip_name] > kMaxTriggerDepth) {
			reported_depth_exceeded = true;
			add_error(diags, "NXG-E060", clip_def.json_path + ".triggers",
				  "trigger nesting depth (" + std::to_string(max_depth_from[clip_name]) +
					  ") exceeds maximum limit (" + std::to_string(kMaxTriggerDepth) + ")");
		}
	}
}

void collect_action_calls(const std::vector<ActionStepDef> &steps,
			  std::vector<std::pair<std::string_view, std::string_view>> &out_calls)
{
	for (const auto &step : steps) {
		if (step.type == ActionStepType::Call && !step.target.empty()) {
			out_calls.emplace_back(step.target, step.json_path);
		} else if (step.type == ActionStepType::If) {
			collect_action_calls(step.then_steps, out_calls);
			collect_action_calls(step.else_steps, out_calls);
		}
	}
}

void validate_actions_graph(const Manifest &manifest, std::vector<Diagnostic> &diags)
{
	std::unordered_map<std::string, int> state;
	std::vector<std::string> stack;

	auto dfs = [&](auto &self, const std::string &act_name) -> void {
		state[act_name] = 1;
		stack.push_back(act_name);

		auto a_it = manifest.actions.find(act_name);
		if (a_it != manifest.actions.end()) {
			std::vector<std::pair<std::string_view, std::string_view>> calls;
			collect_action_calls(a_it->second.steps, calls);
			for (const auto &[target_sv, step_path_sv] : calls) {
				const std::string target(target_sv);
				if (manifest.actions.find(target) == manifest.actions.end()) {
					continue;
				}
				const int target_state = state[target];
				if (target_state == 1) {
					std::string cycle_str;
					auto start_it = std::find(stack.begin(), stack.end(), target);
					for (auto it = start_it; it != stack.end(); ++it) {
						cycle_str += *it + " -> ";
					}
					cycle_str += target;
					add_error(diags, "NXG-E041", std::string(step_path_sv),
						  "action call cycle: " + cycle_str);
				} else if (target_state == 0) {
					self(self, target);
				}
			}
		}

		stack.pop_back();
		state[act_name] = 2;
	};

	for (const std::string &act_name : manifest.action_declaration_order) {
		if (state[act_name] == 0) {
			dfs(dfs, act_name);
		}
	}
}

void validate_ref_path(std::string_view ref_path, std::string_view diag_path, const Manifest &manifest,
		       const std::unordered_map<std::string, const ControlDef *> &controls_by_key,
		       std::unordered_set<std::string> &directly_used_layers, std::vector<Diagnostic> &diags)
{
	std::string_view var_name;
	if (split_var_path(ref_path, var_name)) {
		if (manifest.vars.find(std::string(var_name)) == manifest.vars.end()) {
			add_error(diags, "NXG-E040", std::string(diag_path),
				  "condition references non-existent variable '" + std::string(var_name) + "'");
		}
		return;
	}

	std::string_view ctrl_key;
	if (split_control_path(ref_path, ctrl_key)) {
		if (controls_by_key.find(std::string(ctrl_key)) == controls_by_key.end()) {
			add_error(diags, "NXG-E040", std::string(diag_path),
				  "condition references non-existent control '" + std::string(ctrl_key) + "'");
		}
		return;
	}

	std::string_view layer_name;
	std::string_view prop_name;
	if (split_layer_prop_path(ref_path, layer_name, prop_name)) {
		const std::string lname(layer_name);
		auto l_it = manifest.layers.find(lname);
		if (l_it == manifest.layers.end()) {
			add_error(diags, "NXG-E022", std::string(diag_path),
				  "condition references non-existent layer '" + lname + "'");
			return;
		}
		directly_used_layers.insert(lname);
		if (!get_layer_property_kind(l_it->second.type, prop_name).has_value()) {
			add_error(diags, "NXG-E023", std::string(diag_path),
				  "property '" + std::string(prop_name) + "' is incompatible with layer '" + lname +
					  "'");
		}
		return;
	}

	add_error(diags, "NXG-E030", std::string(diag_path),
		  "invalid reference path '" + std::string(ref_path) +
			  "' (expected 'vars.<name>', 'controls.<key>', or 'layers.<layer>.<prop>')");
}

void validate_condition(const ConditionDef &cond, const Manifest &manifest,
			const std::unordered_map<std::string, const ControlDef *> &controls_by_key,
			std::unordered_set<std::string> &directly_used_layers, std::vector<Diagnostic> &diags,
			std::size_t depth)
{
	if (depth > kMaxConditionDepth) {
		add_error(diags, "NXG-E060", cond.json_path,
			  "condition nesting depth exceeds maximum (" + std::to_string(kMaxConditionDepth) + ")");
		return;
	}

	switch (cond.op) {
	case ConditionOp::Eq:
	case ConditionOp::Ne:
	case ConditionOp::Gt:
	case ConditionOp::Gte:
	case ConditionOp::Lt:
	case ConditionOp::Lte:
		if (cond.lhs.has_value() && cond.lhs->is_ref) {
			validate_ref_path(cond.lhs->ref_path, cond.json_path, manifest, controls_by_key,
					  directly_used_layers, diags);
		}
		if (cond.rhs.has_value() && cond.rhs->is_ref) {
			validate_ref_path(cond.rhs->ref_path, cond.json_path, manifest, controls_by_key,
					  directly_used_layers, diags);
		}
		break;
	case ConditionOp::Empty:
	case ConditionOp::NotEmpty:
		validate_ref_path(cond.target_ref_or_clip, cond.json_path, manifest, controls_by_key,
				  directly_used_layers, diags);
		break;
	case ConditionOp::ClipActive:
		if (!cond.target_ref_or_clip.empty() &&
		    manifest.animations.find(cond.target_ref_or_clip) == manifest.animations.end()) {
			add_error(diags, "NXG-E040", cond.json_path,
				  "clipActive references non-existent clip '" + cond.target_ref_or_clip + "'");
		}
		break;
	case ConditionOp::And:
	case ConditionOp::Or:
	case ConditionOp::Not:
		for (const auto &child : cond.children) {
			if (child) {
				validate_condition(*child, manifest, controls_by_key, directly_used_layers, diags,
						   depth + 1);
			}
		}
		break;
	}
}

void validate_action_steps(const std::vector<ActionStepDef> &steps, const Manifest &manifest,
			   const std::unordered_map<std::string, const ControlDef *> &controls_by_key,
			   std::unordered_set<std::string> &directly_used_layers, std::vector<Diagnostic> &diags,
			   std::size_t if_depth)
{
	if (if_depth > kMaxActionIfDepth) {
		return;
	}

	for (const auto &step : steps) {
		if (step.after_clip.has_value()) {
			if (manifest.animations.find(*step.after_clip) == manifest.animations.end()) {
				add_error(diags, "NXG-E040", step.json_path + ".after",
					  "action step 'after' references non-existent clip '" + *step.after_clip +
						  "'");
			}
		}

		switch (step.type) {
		case ActionStepType::Play:
		case ActionStepType::Stop:
			if (!step.target.empty() &&
			    manifest.animations.find(step.target) == manifest.animations.end()) {
				add_error(diags, "NXG-E040", step.json_path,
					  "action step references non-existent clip '" + step.target + "'");
			}
			break;
		case ActionStepType::Set:
			if (!step.target.empty() && manifest.states.find(step.target) == manifest.states.end()) {
				add_error(diags, "NXG-E040", step.json_path,
					  "action step references non-existent state '" + step.target + "'");
			}
			break;
		case ActionStepType::Call:
			if (!step.target.empty() && manifest.actions.find(step.target) == manifest.actions.end()) {
				add_error(diags, "NXG-E040", step.json_path,
					  "action step references non-existent action '" + step.target + "'");
			}
			break;
		case ActionStepType::SetVar:
			if (!step.target.empty()) {
				auto v_it = manifest.vars.find(step.target);
				if (v_it == manifest.vars.end()) {
					add_error(diags, "NXG-E040", step.json_path,
						  "setVar references non-existent variable '" + step.target + "'");
				} else if (step.value.has_value() && get_property_value_kind(*step.value) !=
									     get_property_value_kind(v_it->second)) {
					add_error(diags, "NXG-E033", step.json_path + ".value",
						  "setVar value type is incompatible with variable '" + step.target +
							  "'");
				}
			}
			break;
		case ActionStepType::Commit:
			if (!step.commit_all) {
				for (const std::string &key : step.commit_keys) {
					auto c_it = controls_by_key.find(key);
					if (c_it == controls_by_key.end()) {
						add_error(diags, "NXG-E040", step.json_path + ".commit",
							  "commit references non-existent control '" + key + "'");
					} else if (c_it->second->binds.empty()) {
						add_error(diags, "NXG-E030", step.json_path + ".commit",
							  "commit target control '" + key + "' has no 'bind'");
					}
				}
			}
			break;
		case ActionStepType::CancelGroup:
			break;
		case ActionStepType::If:
			if (step.condition) {
				validate_condition(*step.condition, manifest, controls_by_key, directly_used_layers,
						   diags, 1);
			}
			validate_action_steps(step.then_steps, manifest, controls_by_key, directly_used_layers, diags,
					      if_depth + 1);
			validate_action_steps(step.else_steps, manifest, controls_by_key, directly_used_layers, diags,
					      if_depth + 1);
			break;
		}
	}
}

} // namespace

void validate_manifest_package(Manifest &manifest, const std::filesystem::path &package_root,
			       std::optional<SvgInspectionResult> &out_svg_info, std::string &out_svg_content,
			       std::vector<Diagnostic> &diagnostics)
{
	// 1. Validate meta.requires.naxtv
	if (manifest.meta.requires_naxtv.has_value()) {
		if (!check_requires_naxtv(*manifest.meta.requires_naxtv)) {
			add_error(diagnostics, "NXG-E002", "meta.requires.naxtv",
				  "template requires NaxTV '" + *manifest.meta.requires_naxtv +
					  "', which is incompatible with version 0.1.0");
		}
	}

	// 2. Resource count limits (NXG-E060)
	if (manifest.layers.size() > kMaxLayers) {
		add_error(diagnostics, "NXG-E060", "layers",
			  "layer count (" + std::to_string(manifest.layers.size()) + ") exceeds maximum (" +
				  std::to_string(kMaxLayers) + ")");
	}
	if (manifest.animations.size() > kMaxClips) {
		add_error(diagnostics, "NXG-E060", "animations",
			  "clip count (" + std::to_string(manifest.animations.size()) + ") exceeds maximum (" +
				  std::to_string(kMaxClips) + ")");
	}

	// 3. Validate fonts (NXG-W002 if missing, NXG-E003 if unsafe/oversize)
	for (const auto &font : manifest.fonts) {
		if (font.file.empty()) {
			continue;
		}
		const AssetCheckResult res = check_package_asset(package_root, font.file, kMaxFontBytes);
		if (res.status == AssetCheckStatus::Missing) {
			add_warning(diagnostics, "NXG-W002", font.json_path + ".file",
				    "package font file '" + font.file + "' is missing; using system fallback");
		} else if (res.status == AssetCheckStatus::UnsafeOrOversize) {
			add_error(diagnostics, "NXG-E003", font.json_path + ".file", res.message);
		}
	}

	// 4. Read and inspect SVG (NXG-E003, NXG-E004, NXG-W005)
	if (!manifest.svg.empty()) {
		auto svg_file = read_package_file_bounded(package_root, manifest.svg, kMaxSvgBytes, "NXG-E003");
		if (svg_file.is_err()) {
			add_error(diagnostics, svg_file.error().code, "svg", svg_file.error().message);
		} else {
			out_svg_content = std::move(svg_file.value());
			auto inspected = inspect_svg(out_svg_content);
			if (inspected.is_err()) {
				add_error(diagnostics, inspected.error().code, "svg", inspected.error().message);
			} else {
				out_svg_info = std::move(inspected.value());
			}
		}
	}

	// 5. Validate layers vs SVG and image assets (NXG-E003, NXG-E010, NXG-E011, NXG-E012, NXG-W001, NXG-W005)
	std::unordered_map<std::string, std::string> svg_id_to_layer_name;
	if (out_svg_info.has_value()) {
		const SvgInspectionResult &svg = *out_svg_info;

		for (const std::string &dup_svg_id : svg.duplicate_ids) {
			add_error(diagnostics, "NXG-E011", "svg", "duplicate id '" + dup_svg_id + "' inside SVG file");
		}

		// Compare canvas size with SVG size / viewBox (NXG-W005)
		const double cw = static_cast<double>(manifest.canvas.width);
		const double ch = static_cast<double>(manifest.canvas.height);
		bool size_mismatch = false;
		if (svg.viewbox_width.has_value() && svg.viewbox_height.has_value()) {
			if (std::abs(*svg.viewbox_width - cw) > 1e-3 || std::abs(*svg.viewbox_height - ch) > 1e-3) {
				size_mismatch = true;
			}
		}
		if (svg.width.has_value() && svg.height.has_value()) {
			if (std::abs(*svg.width - cw) > 1e-3 || std::abs(*svg.height - ch) > 1e-3) {
				size_mismatch = true;
			}
		}
		if (size_mismatch) {
			add_warning(diagnostics, "NXG-W005", "canvas",
				    "canvas dimensions differ from SVG dimensions/viewBox; proportional scale applied");
		}
	}

	for (const std::string &layer_name : manifest.layer_declaration_order) {
		const LayerDef &layer = manifest.layers.at(layer_name);

		if (layer.type == LayerType::Image && !layer.src.empty()) {
			const AssetCheckResult res = check_package_asset(package_root, layer.src, kMaxImageBytes);
			if (res.status != AssetCheckStatus::Ok) {
				add_error(diagnostics, "NXG-E003", layer.json_path + ".src", res.message);
			}
		}

		if (!layer.id.empty()) {
			auto [it, inserted] = svg_id_to_layer_name.emplace(layer.id, layer.name);
			if (!inserted) {
				add_error(diagnostics, "NXG-E011", layer.json_path + ".id",
					  "SVG id '" + layer.id + "' is already used by layer '" + it->second + "'");
			} else if (out_svg_info.has_value()) {
				if (out_svg_info->elements_by_id.find(layer.id) == out_svg_info->elements_by_id.end()) {
					add_error(diagnostics, "NXG-E010", layer.json_path + ".id",
						  "layer id '" + layer.id + "' does not exist in SVG '" + manifest.svg +
							  "'");
				}
			}
		}

		if (layer.mask.has_value()) {
			if (layer.role == LayerRole::Mask) {
				add_error(diagnostics, "NXG-E012", layer.json_path + ".mask",
					  "mask layer '" + layer.name + "' cannot have a mask itself");
			} else {
				auto m_it = manifest.layers.find(*layer.mask);
				if (m_it == manifest.layers.end()) {
					add_error(diagnostics, "NXG-E012", layer.json_path + ".mask",
						  "referenced mask layer '" + *layer.mask + "' does not exist");
				} else if (m_it->second.role != LayerRole::Mask) {
					add_error(diagnostics, "NXG-E012", layer.json_path + ".mask",
						  "layer '" + *layer.mask + "' must have role: \"mask\"");
				} else if (m_it->second.mask.has_value()) {
					add_error(diagnostics, "NXG-E012", layer.json_path + ".mask",
						  "mask of a mask is not supported");
				}
			}
		}
	}

	// Check uncovered visual SVG elements (NXG-W001)
	if (out_svg_info.has_value()) {
		for (const auto &prim : out_svg_info->visual_primitives) {
			bool covered =
				(!prim.id.empty() && svg_id_to_layer_name.find(prim.id) != svg_id_to_layer_name.end());
			if (!covered) {
				for (const std::string &anc_id : prim.ancestor_ids) {
					if (svg_id_to_layer_name.find(anc_id) != svg_id_to_layer_name.end()) {
						covered = true;
						break;
					}
				}
			}
			if (!covered) {
				const std::string desc = prim.id.empty()
								 ? ("<" + prim.tag + ">")
								 : ("<" + prim.tag + " id=\"" + prim.id + "\">");
				add_warning(
					diagnostics, "NXG-W001", "svg",
					"SVG visual element " + desc +
						" is not associated with any declared layer (implicit static background)");
				break;
			}
		}
	}

	// Track which layers are referenced (for NXG-W006)
	std::unordered_set<std::string> directly_used_layers;
	for (const auto &[lname, ldef] : manifest.layers) {
		if (ldef.mask.has_value()) {
			directly_used_layers.insert(*ldef.mask);
			directly_used_layers.insert(lname);
		}
	}

	// 6. Validate animations (NXG-E020..E025, NXG-E060)
	for (const std::string &clip_name : manifest.clip_declaration_order) {
		ClipDef &clip = manifest.animations.at(clip_name);
		if (clip.loop && !clip.duration.has_value()) {
			add_error(diagnostics, "NXG-E024", clip.json_path + ".loop",
				  "clip '" + clip_name + "' has loop: true without 'duration'");
		}

		if (clip.triggers.size() > kMaxTriggersPerClip) {
			add_error(diagnostics, "NXG-E060", clip.json_path + ".triggers",
				  "clip '" + clip_name + "' has " + std::to_string(clip.triggers.size()) +
					  " triggers, exceeding limit (" + std::to_string(kMaxTriggersPerClip) + ")");
		}

		for (auto &track : clip.tracks) {
			std::optional<PropertyValueKind> expected_kind;
			if (!track.layer.empty()) {
				auto l_it = manifest.layers.find(track.layer);
				if (l_it == manifest.layers.end()) {
					add_error(diagnostics, "NXG-E022", track.json_path + ".layer",
						  "track references non-existent layer '" + track.layer + "'");
				} else {
					directly_used_layers.insert(track.layer);
					if (!track.prop.empty()) {
						expected_kind = get_layer_property_kind(l_it->second.type, track.prop);
						if (!expected_kind.has_value()) {
							add_error(
								diagnostics, "NXG-E023", track.json_path + ".prop",
								"property '" + track.prop +
									"' does not exist or is incompatible with layer '" +
									track.layer + "'");
						}
					}
				}
			}

			if (track.has_keys && (track.from.has_value() || track.to.has_value())) {
				add_error(diagnostics, "NXG-E024", track.json_path,
					  "track cannot mix 'keys' with 'from'/'to'");
			} else if (!track.has_keys) {
				if (!track.to.has_value()) {
					add_error(diagnostics, "NXG-E024", track.json_path,
						  "track without 'keys' must specify 'to'");
				}
				if (!track.dur.has_value()) {
					add_error(diagnostics, "NXG-E024", track.json_path,
						  "track with 'from'/'to' requires 'dur'");
				}
				if (expected_kind.has_value()) {
					if (track.from.has_value() &&
					    !coerce_property_value(*track.from, *expected_kind)) {
						add_error(diagnostics, "NXG-E024", track.json_path + ".from",
							  "track 'from' value is incompatible with property '" +
								  track.prop + "'");
					}
					if (track.to.has_value() && !coerce_property_value(*track.to, *expected_kind)) {
						add_error(diagnostics, "NXG-E024", track.json_path + ".to",
							  "track 'to' value is incompatible with property '" +
								  track.prop + "'");
					}
				}
			} else {
				for (std::size_t k = 0; k < track.keys.size(); ++k) {
					if (track.keys[k].time < 0.0) {
						add_error(diagnostics, "NXG-E024", track.json_path + ".keys",
							  "keyframe times must be non-negative");
						break;
					}
					if (k > 0 && track.keys[k].time <= track.keys[k - 1].time) {
						add_error(diagnostics, "NXG-E024", track.json_path + ".keys",
							  "keyframe times in 'keys' must be strictly increasing");
						break;
					}
				}
				if (expected_kind.has_value()) {
					for (std::size_t k = 0; k < track.keys.size(); ++k) {
						if (!coerce_property_value(track.keys[k].value, *expected_kind)) {
							add_error(diagnostics, "NXG-E024",
								  track.json_path + ".keys[" + std::to_string(k) + "]",
								  "keyframe value is incompatible with property '" +
									  track.prop + "'");
						}
					}
				}
			}
		}

		for (const auto &trig : clip.triggers) {
			if (!trig.play.empty() && manifest.animations.find(trig.play) == manifest.animations.end()) {
				add_error(diagnostics, "NXG-E020", trig.json_path + ".play",
					  "trigger references non-existent clip '" + trig.play + "'");
			}
			if (trig.event_kind == TriggerEventKind::OnMarker) {
				if (clip.markers.find(trig.marker_name) == clip.markers.end()) {
					add_error(diagnostics, "NXG-E025", trig.json_path + ".on",
						  "marker '" + trig.marker_name + "' is not defined in clip '" +
							  clip_name + "'");
				}
			}
		}
	}

	validate_triggers_graph(manifest, diagnostics);

	// 7. Validate initialState and states (NXG-E022, NXG-E023, NXG-E033, NXG-E050)
	if (manifest.initial_state.has_value()) {
		if (manifest.states.find(*manifest.initial_state) == manifest.states.end()) {
			add_error(diagnostics, "NXG-E050", "initialState",
				  "initialState '" + *manifest.initial_state + "' does not exist in 'states'");
		}
	}

	for (const std::string &state_name : manifest.state_declaration_order) {
		StateDef &state_def = manifest.states.at(state_name);
		for (auto &entry : state_def.entries) {
			std::string_view var_name;
			if (split_var_path(entry.path, var_name)) {
				auto v_it = manifest.vars.find(std::string(var_name));
				if (v_it == manifest.vars.end()) {
					add_error(diagnostics, "NXG-E040", entry.json_path,
						  "state references non-existent variable '" + std::string(var_name) +
							  "'");
				} else if (get_property_value_kind(entry.value) !=
					   get_property_value_kind(v_it->second)) {
					add_error(diagnostics, "NXG-E033", entry.json_path,
						  "state value for '" + entry.path +
							  "' is incompatible with variable type");
				}
				continue;
			}

			std::string_view layer_name;
			std::string_view prop_name;
			if (!split_layer_prop_path(entry.path, layer_name, prop_name)) {
				add_error(diagnostics, "NXG-E030", entry.json_path,
					  "invalid state property path '" + entry.path + "'");
				continue;
			}
			const std::string lname(layer_name);
			auto l_it = manifest.layers.find(lname);
			if (l_it == manifest.layers.end()) {
				add_error(diagnostics, "NXG-E022", entry.json_path,
					  "state references non-existent layer '" + lname + "'");
				continue;
			}
			directly_used_layers.insert(lname);

			auto kind = get_layer_property_kind(l_it->second.type, prop_name);
			if (!kind.has_value()) {
				add_error(diagnostics, "NXG-E023", entry.json_path,
					  "property '" + std::string(prop_name) + "' is incompatible with layer '" +
						  lname + "'");
				continue;
			}
			if (!coerce_property_value(entry.value, *kind)) {
				add_error(diagnostics, "NXG-E033", entry.json_path,
					  "state value for '" + entry.path + "' is incompatible with property type");
			}
		}
	}

	// 8. Validate panel & controls (NXG-E030..E033, NXG-W003)
	std::unordered_set<std::string> seen_control_keys;
	std::unordered_map<std::string, const ControlDef *> controls_by_key;
	if (manifest.panel.has_value()) {
		for (auto &sec : manifest.panel->sections) {
			for (auto &ctrl : sec.controls) {
				if (!ctrl.key.empty()) {
					if (!seen_control_keys.insert(ctrl.key).second) {
						add_error(diagnostics, "NXG-E031", ctrl.json_path + ".key",
							  "duplicate control key '" + ctrl.key + "'");
					} else {
						controls_by_key.emplace(ctrl.key, &ctrl);
					}
				}

				const bool toggle_has_actions =
					(ctrl.type == ControlType::Toggle &&
					 (ctrl.on_action.has_value() || ctrl.off_action.has_value()));
				const bool requires_bind = (ctrl.type == ControlType::Text ||
							    ctrl.type == ControlType::Number ||
							    (ctrl.type == ControlType::Toggle && !toggle_has_actions) ||
							    ctrl.type == ControlType::Color);
				if (requires_bind && ctrl.binds.empty()) {
					add_error(diagnostics, "NXG-E030", ctrl.json_path + ".bind",
						  "control requires 'bind'");
				}
				if (ctrl.buffered && ctrl.binds.empty()) {
					add_error(diagnostics, "NXG-E030", ctrl.json_path + ".buffered",
						  "buffered control requires 'bind'");
				}

				std::optional<PropertyValueKind> bound_kind;
				std::vector<std::string> bound_text_layers;

				for (const std::string &bind_str : ctrl.binds) {
					std::string_view layer_name;
					std::string_view prop_name;
					if (!split_layer_prop_path(bind_str, layer_name, prop_name)) {
						add_error(diagnostics, "NXG-E030", ctrl.json_path + ".bind",
							  "invalid bind path '" + bind_str +
								  "' (expected 'layers.<layer>.<prop>')");
						continue;
					}
					const std::string lname(layer_name);
					auto l_it = manifest.layers.find(lname);
					if (l_it == manifest.layers.end()) {
						add_error(diagnostics, "NXG-E030", ctrl.json_path + ".bind",
							  "bind references non-existent layer '" + lname + "'");
						continue;
					}
					directly_used_layers.insert(lname);

					auto kind = get_layer_property_kind(l_it->second.type, prop_name);
					if (!kind.has_value()) {
						add_error(diagnostics, "NXG-E030", ctrl.json_path + ".bind",
							  "bind property '" + std::string(prop_name) +
								  "' is incompatible with layer '" + lname + "'");
						continue;
					}

					if (!is_control_type_compatible_with_property(ctrl.type, *kind)) {
						add_error(diagnostics, "NXG-E030", ctrl.json_path + ".bind",
							  "control type is incompatible with bound property '" +
								  bind_str + "'");
						continue;
					}

					if (bound_kind.has_value() && *bound_kind != *kind) {
						add_error(
							diagnostics, "NXG-E030", ctrl.json_path + ".bind",
							"all binds on a control must target properties of the same type");
					}
					bound_kind = *kind;

					if (l_it->second.type == LayerType::Text && prop_name == "text") {
						bound_text_layers.push_back(lname);
						if (l_it->second.clock_format.has_value()) {
							add_warning(diagnostics, "NXG-W004", ctrl.json_path + ".bind",
								    "control binds text of clock layer '" + lname +
									    "' (clock updates automatically)");
						}
					}
				}

				// Validate default value for bound or action-backed toggle controls
				if (ctrl.type == ControlType::Toggle && ctrl.binds.empty() &&
				    ctrl.default_value.has_value()) {
					if (!std::holds_alternative<bool>(*ctrl.default_value)) {
						add_error(diagnostics, "NXG-E033", ctrl.json_path + ".default",
							  "toggle control 'default' must be a boolean");
					}
				} else if (ctrl.type != ControlType::Dropdown && ctrl.default_value.has_value() &&
					   bound_kind.has_value()) {
					if (!coerce_property_value(*ctrl.default_value, *bound_kind)) {
						add_error(
							diagnostics, "NXG-E033", ctrl.json_path + ".default",
							"control 'default' value is incompatible with bound property");
					} else if (ctrl.type == ControlType::Number &&
						   std::holds_alternative<double>(*ctrl.default_value)) {
						const double d = std::get<double>(*ctrl.default_value);
						if ((ctrl.min.has_value() && d < *ctrl.min) ||
						    (ctrl.max.has_value() && d > *ctrl.max)) {
							add_error(
								diagnostics, "NXG-E033", ctrl.json_path + ".default",
								"number control 'default' is outside [min, max] range");
						}
					}
				}

				if (ctrl.type == ControlType::Dropdown) {
					bool default_matched = !ctrl.default_value.has_value();
					for (auto &opt : ctrl.options) {
						if (opt.apply.has_value()) {
							auto s_it = manifest.states.find(*opt.apply);
							if (s_it == manifest.states.end()) {
								add_error(
									diagnostics, "NXG-E032",
									opt.json_path + ".apply",
									"dropdown option references non-existent state '" +
										*opt.apply + "'");
							}
							if (ctrl.default_value.has_value()) {
								if (const auto *def_str = std::get_if<std::string>(
									    &*ctrl.default_value)) {
									if (*def_str == *opt.apply) {
										default_matched = true;
									}
								}
							}
						} else if (opt.value.has_value()) {
							if (ctrl.binds.empty()) {
								add_error(
									diagnostics, "NXG-E030", ctrl.json_path,
									"dropdown with 'value' options requires 'bind'");
							} else if (bound_kind.has_value()) {
								if (!coerce_property_value(*opt.value, *bound_kind)) {
									add_error(
										diagnostics, "NXG-E033",
										opt.json_path + ".value",
										"dropdown option 'value' is incompatible with bound property");
								} else if (ctrl.default_value.has_value()) {
									PropertyValue def_copy = *ctrl.default_value;
									if (coerce_property_value(def_copy,
												  *bound_kind) &&
									    def_copy == *opt.value) {
										default_matched = true;
									}
								}
							}
						}
					}
					if (!default_matched && !ctrl.options.empty()) {
						add_error(diagnostics, "NXG-E033", ctrl.json_path + ".default",
							  "dropdown 'default' does not match any option");
					}
				} else if (ctrl.type == ControlType::Toggle) {
					if (ctrl.on_action.has_value() &&
					    manifest.actions.find(*ctrl.on_action) == manifest.actions.end()) {
						add_error(diagnostics, "NXG-E032", ctrl.json_path + ".onAction",
							  "toggle 'onAction' references non-existent action '" +
								  *ctrl.on_action + "'");
					}
					if (ctrl.off_action.has_value() &&
					    manifest.actions.find(*ctrl.off_action) == manifest.actions.end()) {
						add_error(diagnostics, "NXG-E032", ctrl.json_path + ".offAction",
							  "toggle 'offAction' references non-existent action '" +
								  *ctrl.off_action + "'");
					}
				} else if (ctrl.type == ControlType::Button) {
					if (!ctrl.action.empty() &&
					    manifest.actions.find(ctrl.action) == manifest.actions.end()) {
						add_error(diagnostics, "NXG-E032", ctrl.json_path + ".action",
							  "button references non-existent action '" + ctrl.action +
								  "'");
					}
				} else if (ctrl.type == ControlType::Text) {
					if (ctrl.submit_action.has_value() &&
					    manifest.actions.find(*ctrl.submit_action) == manifest.actions.end()) {
						add_error(
							diagnostics, "NXG-E032", ctrl.json_path + ".submitAction",
							"text control 'submitAction' references non-existent action '" +
								*ctrl.submit_action + "'");
					}

					// Check NXG-W003 for maxLength or default text against SVG frame width
					if (out_svg_info.has_value()) {
						for (const std::string &tl_name : bound_text_layers) {
							const LayerDef &tl = manifest.layers.at(tl_name);
							if (tl.overflow == TextOverflow::ScaleX) {
								continue;
							}
							auto elem_it = out_svg_info->elements_by_id.find(tl.id);
							if (elem_it == out_svg_info->elements_by_id.end() ||
							    !elem_it->second.width.has_value()) {
								continue;
							}
							const double frame_w = *elem_it->second.width;
							const double eff_size = (tl.overflow == TextOverflow::Shrink)
											? tl.min_size
											: tl.size;
							const int lines = (tl.overflow == TextOverflow::Wrap)
										  ? std::max(1, tl.max_lines)
										  : 1;
							const double capacity_px = frame_w * static_cast<double>(lines);
							const double char_w = eff_size * 0.4;

							if (ctrl.max_length.has_value() &&
							    static_cast<double>(*ctrl.max_length) * char_w >
								    capacity_px) {
								add_warning(
									diagnostics, "NXG-W003",
									ctrl.json_path + ".maxLength",
									"control 'maxLength' (" +
										std::to_string(*ctrl.max_length) +
										") likely exceeds text frame width of layer '" +
										tl_name + "'");
							}
							if (ctrl.default_value.has_value()) {
								if (const auto *s = std::get_if<std::string>(
									    &*ctrl.default_value)) {
									if (!s->empty() &&
									    static_cast<double>(s->size()) * char_w >
										    capacity_px) {
										add_warning(
											diagnostics, "NXG-W003",
											ctrl.json_path + ".default",
											"default text likely exceeds text frame width of layer '" +
												tl_name + "'");
									}
								}
							}
						}
					}
				}
			}
		}
	}

	// 9. Validate actions (NXG-E040, NXG-E041)
	for (const std::string &act_name : manifest.action_declaration_order) {
		const auto &steps = manifest.actions.at(act_name).steps;
		validate_action_steps(steps, manifest, controls_by_key, directly_used_layers, diagnostics, 0);
	}

	validate_actions_graph(manifest, diagnostics);

	// 10. Post-process warnings on layers: NXG-W003 (layer default text) and NXG-W006 (unused layer)
	for (const std::string &layer_name : manifest.layer_declaration_order) {
		const LayerDef &layer = manifest.layers.at(layer_name);

		if (layer.type == LayerType::Text && !layer.text.empty() && layer.overflow != TextOverflow::ScaleX &&
		    out_svg_info.has_value()) {
			auto elem_it = out_svg_info->elements_by_id.find(layer.id);
			if (elem_it != out_svg_info->elements_by_id.end() && elem_it->second.width.has_value()) {
				const double frame_w = *elem_it->second.width;
				const double eff_size = (layer.overflow == TextOverflow::Shrink) ? layer.min_size
												 : layer.size;
				const int lines = (layer.overflow == TextOverflow::Wrap) ? std::max(1, layer.max_lines)
											 : 1;
				const double capacity_px = frame_w * static_cast<double>(lines);
				if (static_cast<double>(layer.text.size()) * eff_size * 0.4 > capacity_px) {
					add_warning(diagnostics, "NXG-W003", layer.json_path + ".text",
						    "layer default 'text' likely exceeds SVG frame width");
				}
			}
		}

		bool used = directly_used_layers.count(layer_name) > 0 || layer.clock_format.has_value();
		if (!used && out_svg_info.has_value() && !layer.id.empty()) {
			auto elem_it = out_svg_info->elements_by_id.find(layer.id);
			if (elem_it != out_svg_info->elements_by_id.end()) {
				for (const std::string &anc_id : elem_it->second.ancestor_ids) {
					auto anc_layer_it = svg_id_to_layer_name.find(anc_id);
					if (anc_layer_it != svg_id_to_layer_name.end() &&
					    directly_used_layers.count(anc_layer_it->second) > 0) {
						used = true;
						break;
					}
				}
			}
		}

		if (!used) {
			add_warning(diagnostics, "NXG-W006", layer.json_path,
				    "declared layer '" + layer_name +
					    "' is never used in animations, controls, states, or masks");
		}
	}
}

TemplateLoadResult load_template_package(const std::filesystem::path &package_root)
{
	TemplateLoadResult result;

	std::error_code ec;
	if (package_root.empty() || !std::filesystem::exists(package_root, ec) ||
	    !std::filesystem::is_directory(package_root, ec) || ec) {
		result.diagnostics.push_back(
			Diagnostic{DiagnosticSeverity::Error, "NXG-E003", "", "template directory does not exist"});
		return result;
	}

	auto manifest_file = read_package_file_bounded(package_root, "manifest.json", kMaxManifestBytes, "NXG-E001");
	if (manifest_file.is_err()) {
		result.diagnostics.push_back(Diagnostic{DiagnosticSeverity::Error, manifest_file.error().code, "",
							manifest_file.error().message});
		return result;
	}

	auto parsed_manifest = parse_manifest_json(manifest_file.value(), result.diagnostics);
	if (!parsed_manifest.has_value()) {
		return result;
	}

	std::optional<SvgInspectionResult> svg_info;
	std::string svg_content;
	validate_manifest_package(*parsed_manifest, package_root, svg_info, svg_content, result.diagnostics);

	attach_diagnostic_locations(result.diagnostics, JsonLocationIndex::build(manifest_file.value()));

	bool has_errors = false;
	for (const auto &d : result.diagnostics) {
		if (d.severity == DiagnosticSeverity::Error) {
			has_errors = true;
			break;
		}
	}

	if (!has_errors && svg_info.has_value()) {
		std::vector<LoadedFontData> loaded_fonts;
		for (const auto &font : parsed_manifest->fonts) {
			if (font.file.empty()) {
				continue;
			}
			auto font_bytes = read_package_file_bounded(package_root, font.file, kMaxFontBytes, "NXG-E003");
			if (font_bytes.is_ok()) {
				loaded_fonts.push_back(LoadedFontData{
					font.family,
					font.file,
					std::move(font_bytes.value()),
				});
			}
		}

		result.loaded = LoadedTemplate{
			std::move(*parsed_manifest),
			std::move(svg_content),
			std::move(*svg_info),
			std::move(loaded_fonts),
		};
	}

	return result;
}

} // namespace naxtv::gc

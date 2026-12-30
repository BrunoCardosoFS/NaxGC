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

#include "modules/gc/core/anim/animator.hpp"

#include <algorithm>
#include <cmath>

#include "modules/gc/core/anim/interpolator.hpp"
#include "common/util/color.hpp"
#include "modules/gc/core/util/property_path.hpp"

namespace naxtv::gc {

namespace {

enum class RefValKind {
	Missing,
	Bool,
	Number,
	String,
	Color,
};

struct ZeroAllocValueView {
	RefValKind kind{RefValKind::Missing};
	bool bool_val{false};
	double num_val{0.0};
	std::string_view str_val{};
	Color color_val{};
};

ZeroAllocValueView view_from_property_value(const PropertyValue &pv) noexcept
{
	ZeroAllocValueView out;
	if (const auto *b = std::get_if<bool>(&pv)) {
		out.kind = RefValKind::Bool;
		out.bool_val = *b;
	} else if (const auto *d = std::get_if<double>(&pv)) {
		out.kind = RefValKind::Number;
		out.num_val = *d;
	} else if (const auto *s = std::get_if<std::string>(&pv)) {
		out.kind = RefValKind::String;
		out.str_val = *s;
	} else if (const auto *c = std::get_if<Color>(&pv)) {
		out.kind = RefValKind::Color;
		out.color_val = *c;
	}
	return out;
}

ZeroAllocValueView resolve_ref_view(const Scene &scene, std::string_view ref_path) noexcept
{
	std::string_view var_name;
	if (split_var_path(ref_path, var_name)) {
		if (const PropertyValue *pv = scene.get_var(var_name)) {
			return view_from_property_value(*pv);
		}
		return {};
	}

	std::string_view ctrl_key;
	if (split_control_path(ref_path, ctrl_key)) {
		if (const PropertyValue *pv = scene.find_control_value(ctrl_key)) {
			return view_from_property_value(*pv);
		}
		return {};
	}

	std::string_view layer_name;
	std::string_view prop_name;
	if (split_layer_prop_path(ref_path, layer_name, prop_name)) {
		const SceneLayer *layer = scene.find_layer(layer_name);
		if (!layer) {
			return {};
		}
		const PropertyId pid = parse_property_id(prop_name);
		switch (pid) {
		case PropertyId::X:
			return ZeroAllocValueView{RefValKind::Number, false, layer->props.x.effective(), {}, {}};
		case PropertyId::Y:
			return ZeroAllocValueView{RefValKind::Number, false, layer->props.y.effective(), {}, {}};
		case PropertyId::Scale:
			return ZeroAllocValueView{RefValKind::Number, false, layer->props.scale.effective(), {}, {}};
		case PropertyId::ScaleX:
			return ZeroAllocValueView{RefValKind::Number, false, layer->props.scale_x.effective(), {}, {}};
		case PropertyId::ScaleY:
			return ZeroAllocValueView{RefValKind::Number, false, layer->props.scale_y.effective(), {}, {}};
		case PropertyId::Rotation:
			return ZeroAllocValueView{RefValKind::Number, false, layer->props.rotation.effective(), {}, {}};
		case PropertyId::Opacity:
			return ZeroAllocValueView{RefValKind::Number, false, layer->props.opacity.effective(), {}, {}};
		case PropertyId::Visible:
			return ZeroAllocValueView{RefValKind::Bool, layer->props.visible.effective(), 0.0, {}, {}};
		case PropertyId::Fill: {
			const auto &opt = layer->props.fill.effective();
			if (!opt.has_value()) {
				return {};
			}
			return ZeroAllocValueView{RefValKind::Color, false, 0.0, {}, *opt};
		}
		case PropertyId::Stroke: {
			const auto &opt = layer->props.stroke.effective();
			if (!opt.has_value()) {
				return {};
			}
			return ZeroAllocValueView{RefValKind::Color, false, 0.0, {}, *opt};
		}
		case PropertyId::StrokeWidth: {
			const auto &opt = layer->props.stroke_width.effective();
			return ZeroAllocValueView{RefValKind::Number, false, opt.value_or(0.0), {}, {}};
		}
		case PropertyId::Text:
			return ZeroAllocValueView{RefValKind::String, false, 0.0, layer->props.text.effective(), {}};
		case PropertyId::Color:
			return ZeroAllocValueView{RefValKind::Color, false, 0.0, {}, layer->props.color.effective()};
		case PropertyId::Size:
			return ZeroAllocValueView{RefValKind::Number, false, layer->props.size.effective(), {}, {}};
		case PropertyId::Src:
			return ZeroAllocValueView{RefValKind::String, false, 0.0, layer->props.src.effective(), {}};
		case PropertyId::Invalid:
			return {};
		}
	}

	return {};
}

ZeroAllocValueView resolve_operand_view(const Scene &scene, const ConditionOperand &op) noexcept
{
	return op.is_ref ? resolve_ref_view(scene, op.ref_path) : view_from_property_value(op.literal);
}

bool is_whitespace_only(std::string_view sv) noexcept
{
	for (char c : sv) {
		if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
			return false;
		}
	}
	return true;
}

bool values_equal(const ZeroAllocValueView &a, const ZeroAllocValueView &b) noexcept
{
	if (a.kind != b.kind) {
		return false;
	}
	switch (a.kind) {
	case RefValKind::Missing:
		return true;
	case RefValKind::Bool:
		return a.bool_val == b.bool_val;
	case RefValKind::Number:
		return std::abs(a.num_val - b.num_val) <= 1e-9;
	case RefValKind::String:
		return a.str_val == b.str_val;
	case RefValKind::Color:
		return a.color_val == b.color_val;
	}
	return false;
}

bool compare_values(const ZeroAllocValueView &a, const ZeroAllocValueView &b, ConditionOp op) noexcept
{
	switch (op) {
	case ConditionOp::Eq:
		return values_equal(a, b);
	case ConditionOp::Ne:
		return !values_equal(a, b);
	case ConditionOp::Gt:
		return a.kind == RefValKind::Number && b.kind == RefValKind::Number && a.num_val > b.num_val;
	case ConditionOp::Gte:
		return a.kind == RefValKind::Number && b.kind == RefValKind::Number && a.num_val >= b.num_val;
	case ConditionOp::Lt:
		return a.kind == RefValKind::Number && b.kind == RefValKind::Number && a.num_val < b.num_val;
	case ConditionOp::Lte:
		return a.kind == RefValKind::Number && b.kind == RefValKind::Number && a.num_val <= b.num_val;
	default:
		return false;
	}
}

} // namespace

Animator::Animator()
{
	active_instances_.reserve(32);
	queued_actions_.reserve(16);
	prev_animated_handles_.reserve(64);
	curr_animated_handles_.reserve(64);
	ready_steps_scratch_.reserve(16);
	finished_ready_scratch_.reserve(16);
	spawns_scratch_.reserve(16);
	next_spawns_scratch_.reserve(16);
	evaluated_props_scratch_.reserve(64);
	finished_ids_scratch_.reserve(16);
	finished_entries_scratch_.reserve(16);
	stop_ids_scratch_.reserve(16);
}

void Animator::set_target(const Manifest *manifest, Scene *scene, bool apply_initial_state)
{
	reset();
	manifest_ = manifest;
	scene_ = scene;
	clip_lookup_.clear();
	action_lookup_.clear();

	if (manifest_) {
		for (const auto &kv : manifest_->animations) {
			clip_lookup_.emplace(kv.first, &kv.second);
		}
		for (const auto &kv : manifest_->actions) {
			action_lookup_.emplace(kv.first, &kv.second);
		}
	}

	if (apply_initial_state && manifest_ && scene_ && manifest_->initial_state.has_value()) {
		scene_->apply_state(*manifest_->initial_state);
		scene_->evaluate_transforms();
	}
}

void Animator::reset()
{
	action_scheduler_.clear();
	queued_actions_.clear();

	if (scene_) {
		for (const uint32_t handle : prev_animated_handles_) {
			scene_->clear_layer_property_animated_fast(prop_handle_layer(handle), prop_handle_id(handle));
		}
		scene_->evaluate_transforms();
	}

	if (callbacks_.on_clip_finished) {
		for (const auto &inst : active_instances_) {
			if (!inst->is_stopped()) {
				callbacks_.on_clip_finished(inst->clip_name(), true);
			}
		}
	}

	prev_animated_handles_.clear();
	curr_animated_handles_.clear();
	active_instances_.clear();
}

std::optional<std::string_view> Animator::find_clip_name_by_id(uint64_t instance_id) const noexcept
{
	for (const auto &inst : active_instances_) {
		if (inst->id() == instance_id) {
			return inst->clip_name();
		}
	}
	return std::nullopt;
}

uint64_t Animator::find_latest_active_instance_id(std::string_view clip_name) const noexcept
{
	for (auto it = active_instances_.rbegin(); it != active_instances_.rend(); ++it) {
		if (!(*it)->is_stopped() && (*it)->clip_name() == clip_name) {
			return (*it)->id();
		}
	}
	return 0;
}

const ClipDef *Animator::find_clip_def(std::string_view clip_name) const noexcept
{
	auto it = clip_lookup_.find(clip_name);
	return (it != clip_lookup_.end()) ? it->second : nullptr;
}

Result<void> Animator::play(std::string_view clip_name, double start_offset, double speed, TriggerMode mode,
			    std::optional<uint64_t> parent_id, std::string_view queue_name)
{
	if (!manifest_ || !scene_) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}

	const ClipDef *clip_def = find_clip_def(clip_name);
	if (!clip_def) {
		return Result<void>::err(Error{"NXG-R003", "clip '" + std::string(clip_name) + "' does not exist"});
	}

	// Check retrigger policy
	if (clip_def->retrigger == RetriggerPolicy::Ignore) {
		if (is_clip_active(clip_name)) {
			return Result<void>::ok();
		}
	} else if (clip_def->retrigger == RetriggerPolicy::Restart) {
		// Stop any existing instances of this clip
		stop_ids_scratch_.clear();
		for (const auto &inst : active_instances_) {
			if (inst->clip_name() == clip_name) {
				stop_ids_scratch_.push_back(inst->id());
			}
		}
		for (uint64_t sid : stop_ids_scratch_) {
			stop_instance_recursive(sid);
		}
	}

	const uint64_t inst_id = ++next_instance_id_;
	auto inst = std::make_unique<ClipInstance>(inst_id, *clip_def, *scene_, start_offset, speed, mode, parent_id,
						   queue_name);

	std::optional<std::string_view> parent_name;
	if (parent_id.has_value()) {
		parent_name = find_clip_name_by_id(*parent_id);
		for (auto &existing : active_instances_) {
			if (existing->id() == *parent_id) {
				existing->add_child(inst_id);
				break;
			}
		}
	}

	spawns_scratch_.clear();
	inst->check_initial_triggers(spawns_scratch_);
	active_instances_.push_back(std::move(inst));

	if (callbacks_.on_clip_started) {
		callbacks_.on_clip_started(clip_name, parent_name);
	}

	if (!spawns_scratch_.empty()) {
		spawn_trigger_children(spawns_scratch_, 1);
	}

	return Result<void>::ok();
}

void Animator::stop_instance_recursive(uint64_t instance_id)
{
	for (auto &inst : active_instances_) {
		if (inst->id() == instance_id) {
			inst->mark_stopped();
			// Stop linked children recursively
			for (uint64_t child_id : inst->children_ids()) {
				for (const auto &cand : active_instances_) {
					if (cand->id() == child_id && cand->mode() == TriggerMode::Linked) {
						stop_instance_recursive(child_id);
						break;
					}
				}
			}
			break;
		}
	}
}

Result<void> Animator::stop(std::string_view clip_name)
{
	if (!manifest_) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}

	if (!find_clip_def(clip_name)) {
		return Result<void>::err(Error{"NXG-R003", "clip '" + std::string(clip_name) + "' does not exist"});
	}

	stop_ids_scratch_.clear();
	for (const auto &inst : active_instances_) {
		if (inst->clip_name() == clip_name) {
			stop_ids_scratch_.push_back(inst->id());
		}
	}

	for (uint64_t id : stop_ids_scratch_) {
		stop_instance_recursive(id);
	}

	return Result<void>::ok();
}

bool Animator::evaluate_condition(const ConditionDef &cond) const noexcept
{
	if (!scene_) {
		return false;
	}
	switch (cond.op) {
	case ConditionOp::Eq:
	case ConditionOp::Ne:
	case ConditionOp::Gt:
	case ConditionOp::Gte:
	case ConditionOp::Lt:
	case ConditionOp::Lte:
		if (!cond.lhs.has_value() || !cond.rhs.has_value()) {
			return false;
		}
		return compare_values(resolve_operand_view(*scene_, *cond.lhs),
				      resolve_operand_view(*scene_, *cond.rhs), cond.op);
	case ConditionOp::Empty: {
		const ZeroAllocValueView v = resolve_ref_view(*scene_, cond.target_ref_or_clip);
		if (v.kind == RefValKind::Missing) {
			return true;
		}
		return v.kind == RefValKind::String && is_whitespace_only(v.str_val);
	}
	case ConditionOp::NotEmpty: {
		const ZeroAllocValueView v = resolve_ref_view(*scene_, cond.target_ref_or_clip);
		return v.kind == RefValKind::String && !is_whitespace_only(v.str_val);
	}
	case ConditionOp::ClipActive:
		return is_clip_active(cond.target_ref_or_clip);
	case ConditionOp::And:
		for (const auto &child : cond.children) {
			if (!child || !evaluate_condition(*child)) {
				return false;
			}
		}
		return !cond.children.empty();
	case ConditionOp::Or:
		for (const auto &child : cond.children) {
			if (child && evaluate_condition(*child)) {
				return true;
			}
		}
		return false;
	case ConditionOp::Not:
		return !cond.children.empty() && cond.children.front() && !evaluate_condition(*cond.children.front());
	}
	return false;
}

bool Animator::is_queue_busy(std::string_view queue) const noexcept
{
	if (queue.empty()) {
		return false;
	}
	if (action_scheduler_.has_pending_for_queue(queue)) {
		return true;
	}
	for (const auto &inst : active_instances_) {
		if (!inst->is_stopped() && !inst->clip_def().loop && inst->queue_name() == queue) {
			return true;
		}
	}
	return false;
}

void Animator::interrupt_queue(std::string_view queue)
{
	if (queue.empty()) {
		return;
	}
	queued_actions_.erase(std::remove_if(queued_actions_.begin(), queued_actions_.end(),
					     [queue](const QueuedAction &qa) { return qa.queue == queue; }),
			      queued_actions_.end());

	action_scheduler_.cancel_queue(queue);

	stop_ids_scratch_.clear();
	for (const auto &inst : active_instances_) {
		if (!inst->is_stopped() && !inst->clip_def().loop && inst->queue_name() == queue) {
			stop_ids_scratch_.push_back(inst->id());
		}
	}
	for (uint64_t sid : stop_ids_scratch_) {
		stop_instance_recursive(sid);
	}
}

void Animator::enqueue_action(std::string_view queue, const ActionDef *action)
{
	for (auto &qa : queued_actions_) {
		if (qa.queue == queue) {
			qa.action = action;
			return;
		}
	}
	queued_actions_.push_back(QueuedAction{queue, action});
}

void Animator::drain_ready_queued_actions()
{
	std::size_t safety = 0;
	while (!queued_actions_.empty() && safety < 16) {
		++safety;
		bool launched = false;
		for (std::size_t i = 0; i < queued_actions_.size(); ++i) {
			if (!is_queue_busy(queued_actions_[i].queue)) {
				const QueuedAction qa = queued_actions_[i];
				queued_actions_.erase(queued_actions_.begin() + static_cast<std::ptrdiff_t>(i));
				if (qa.action) {
					execute_step_list(qa.action->steps, 0.0, qa.queue);
				}
				launched = true;
				break;
			}
		}
		if (!launched) {
			break;
		}
	}
}

void Animator::execute_step_list(const std::vector<ActionStepDef> &steps, double residual_time,
				 std::string_view active_queue)
{
	for (const auto &step : steps) {
		if (step.after_clip.has_value()) {
			const uint64_t wait_id = find_latest_active_instance_id(*step.after_clip);
			if (wait_id != 0) {
				action_scheduler_.schedule_after(&step, wait_id, active_queue);
				continue;
			}
		}
		if (step.delay > 0.0) {
			action_scheduler_.schedule_delay(&step, active_queue);
		} else {
			execute_action_step(step, residual_time, active_queue);
		}
	}
}

Result<void> Animator::run_action(std::string_view action_name)
{
	if (!manifest_ || !scene_) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}

	const auto it = action_lookup_.find(action_name);
	if (it == action_lookup_.end() || !it->second) {
		return Result<void>::err(Error{"NXG-R003", "action '" + std::string(action_name) + "' does not exist"});
	}

	const ActionDef *act = it->second;
	if (act->policy == ActionPolicy::Interrupt) {
		interrupt_queue(act->queue);
		execute_step_list(act->steps, 0.0, act->queue);
		return Result<void>::ok();
	}

	if (is_queue_busy(act->queue)) {
		enqueue_action(act->queue, act);
		return Result<void>::ok();
	}

	execute_step_list(act->steps, 0.0, act->queue);
	return Result<void>::ok();
}

void Animator::execute_action_step(const ActionStepDef &step, double residual_time, std::string_view active_queue)
{
	switch (step.type) {
	case ActionStepType::Play:
		play(step.target, residual_time, 1.0, TriggerMode::Detached, std::nullopt, active_queue);
		break;
	case ActionStepType::Stop:
		stop(step.target);
		break;
	case ActionStepType::Set:
		apply_state(step.target);
		break;
	case ActionStepType::Call: {
		const auto it = action_lookup_.find(step.target);
		if (it != action_lookup_.end() && it->second) {
			execute_step_list(it->second->steps, residual_time, active_queue);
		}
		break;
	}
	case ActionStepType::SetVar:
		if (scene_ && step.value.has_value()) {
			scene_->set_var(step.target, *step.value);
		}
		break;
	case ActionStepType::Commit:
		if (callbacks_.on_commit_controls) {
			callbacks_.on_commit_controls(step);
		}
		break;
	case ActionStepType::CancelGroup:
		action_scheduler_.cancel_group(step.target);
		break;
	case ActionStepType::If:
		if (step.condition) {
			const bool cond_ok = evaluate_condition(*step.condition);
			execute_step_list(cond_ok ? step.then_steps : step.else_steps, residual_time, active_queue);
		}
		break;
	}
}

Result<void> Animator::apply_state(std::string_view state_name)
{
	if (!scene_) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}
	const auto res = scene_->apply_state(state_name);
	if (res.is_ok()) {
		scene_->evaluate_transforms();
		if (callbacks_.on_state_applied) {
			callbacks_.on_state_applied(state_name);
		}
	}
	return res;
}

bool Animator::are_linked_children_finished(const ClipInstance &inst,
					    const std::vector<uint64_t> &finishing_ids) const noexcept
{
	for (uint64_t child_id : inst.children_ids()) {
		if (std::find(finishing_ids.begin(), finishing_ids.end(), child_id) != finishing_ids.end()) {
			continue;
		}
		for (const auto &cand : active_instances_) {
			if (cand->id() == child_id && cand->mode() == TriggerMode::Linked) {
				return false;
			}
		}
	}
	return true;
}

void Animator::spawn_trigger_children(std::vector<TriggerSpawnRequest> &requests, std::size_t depth)
{
	if (depth > kMaxTriggerDepth || requests.empty() || !manifest_ || !scene_) {
		requests.clear();
		return;
	}

	std::vector<TriggerSpawnRequest> local_requests;
	local_requests.swap(requests);
	next_spawns_scratch_.clear();

	for (const auto &req : local_requests) {
		const ClipDef *clip_def = find_clip_def(req.clip_name);
		if (!clip_def) {
			continue;
		}

		if (clip_def->retrigger == RetriggerPolicy::Restart) {
			stop_ids_scratch_.clear();
			for (const auto &inst : active_instances_) {
				if (inst->clip_name() == req.clip_name) {
					stop_ids_scratch_.push_back(inst->id());
				}
			}
			for (uint64_t sid : stop_ids_scratch_) {
				stop_instance_recursive(sid);
			}
		} else if (clip_def->retrigger == RetriggerPolicy::Ignore) {
			if (is_clip_active(req.clip_name)) {
				continue;
			}
		}

		const uint64_t inst_id = ++next_instance_id_;
		auto child_inst = std::make_unique<ClipInstance>(inst_id, *clip_def, *scene_,
								 req.residual_time * req.speed, req.speed, req.mode,
								 req.parent_id, req.queue_name);

		std::optional<std::string_view> parent_name;
		if (req.parent_id != 0) {
			parent_name = find_clip_name_by_id(req.parent_id);
			for (auto &parent_inst : active_instances_) {
				if (parent_inst->id() == req.parent_id) {
					parent_inst->add_child(inst_id);
					break;
				}
			}
		}

		child_inst->check_initial_triggers(next_spawns_scratch_);
		active_instances_.push_back(std::move(child_inst));

		if (callbacks_.on_clip_started) {
			callbacks_.on_clip_started(req.clip_name, parent_name);
		}
	}

	if (!next_spawns_scratch_.empty()) {
		spawn_trigger_children(next_spawns_scratch_, depth + 1);
	}
}

void Animator::tick(double seconds)
{
	if (!manifest_ || !scene_) {
		return;
	}

	if (active_instances_.empty() && !action_scheduler_.has_pending() && prev_animated_handles_.empty() &&
	    queued_actions_.empty()) {
		return;
	}

	const double dt = max_dt_.has_value() ? std::clamp(seconds, 0.0, *max_dt_) : std::max(0.0, seconds);

	// 1. Advance delayed action steps
	if (action_scheduler_.has_pending()) {
		action_scheduler_.advance(dt, ready_steps_scratch_);
		for (const auto &ready : ready_steps_scratch_) {
			if (ready.step) {
				execute_action_step(*ready.step, ready.residual_time, ready.action_queue);
			}
		}
	}

	// 2. Advance active clip instances and collect trigger requests
	spawns_scratch_.clear();
	for (auto &inst : active_instances_) {
		inst->advance(dt, spawns_scratch_);
	}

	if (!spawns_scratch_.empty()) {
		spawn_trigger_children(spawns_scratch_, 1);
	}

	// 3. Evaluate tracks across all active instances
	for (auto &inst : active_instances_) {
		if (!inst->is_stopped()) {
			inst->evaluate_tracks(*scene_);
		}
	}

	// Conflict resolution & property writing (linear scan over small scratch vector -> 0 heap allocs)
	evaluated_props_scratch_.clear();
	curr_animated_handles_.clear();

	for (const auto &inst : active_instances_) {
		if (inst->is_stopped()) {
			continue;
		}

		for (const auto &ts : inst->track_states()) {
			if (!ts.is_active || !ts.last_evaluated_value.has_value() ||
			    ts.prop_handle == kInvalidPropHandle) {
				continue;
			}

			if (std::find(curr_animated_handles_.begin(), curr_animated_handles_.end(), ts.prop_handle) ==
			    curr_animated_handles_.end()) {
				curr_animated_handles_.push_back(ts.prop_handle);
			}

			EvaluatedProp *found = nullptr;
			for (auto &ep : evaluated_props_scratch_) {
				if (ep.handle == ts.prop_handle) {
					found = &ep;
					break;
				}
			}
			if (!found) {
				evaluated_props_scratch_.push_back(EvaluatedProp{ts.prop_handle, ts.layer_index,
										 ts.prop_id, *ts.last_evaluated_value});
			} else {
				found->value = combine_blended_value(found->value, *ts.last_evaluated_value, ts.blend);
			}
		}
	}

	// Apply updated animated values to scene
	for (const auto &entry : evaluated_props_scratch_) {
		scene_->set_layer_property_animated_fast(entry.layer_index, entry.prop_id, entry.value);
	}

	// Clear properties that are no longer animated
	for (const uint32_t prev_handle : prev_animated_handles_) {
		if (std::find(curr_animated_handles_.begin(), curr_animated_handles_.end(), prev_handle) ==
		    curr_animated_handles_.end()) {
			scene_->clear_layer_property_animated_fast(prop_handle_layer(prev_handle),
								   prop_handle_id(prev_handle));
		}
	}
	prev_animated_handles_.swap(curr_animated_handles_);
	curr_animated_handles_.clear();

	// 4. Handle finished or stopped instances
	finished_ids_scratch_.clear();

	bool progress = true;
	while (progress) {
		progress = false;
		for (const auto &inst : active_instances_) {
			if (std::find(finished_ids_scratch_.begin(), finished_ids_scratch_.end(), inst->id()) !=
			    finished_ids_scratch_.end()) {
				continue;
			}
			if (inst->is_stopped() || (!inst->clip_def().loop && inst->own_tracks_completed() &&
						   are_linked_children_finished(*inst, finished_ids_scratch_))) {
				finished_ids_scratch_.push_back(inst->id());
				progress = true;
			}
		}
	}

	for (uint64_t fid : finished_ids_scratch_) {
		for (const auto &inst : active_instances_) {
			if (inst->id() != fid) {
				continue;
			}
			if (!inst->is_stopped() && !inst->clip_def().loop && inst->own_tracks_completed()) {
				if (inst->clip_def().on_end == OnEndPolicy::Hold) {
					for (const auto &ts : inst->track_states()) {
						if (ts.last_evaluated_value.has_value() &&
						    ts.prop_handle != kInvalidPropHandle) {
							scene_->set_layer_property_base_fast(ts.layer_index, ts.prop_id,
											     *ts.last_evaluated_value);
							scene_->clear_layer_property_animated_fast(ts.layer_index,
												   ts.prop_id);
						}
					}
				} else if (inst->clip_def().on_end == OnEndPolicy::Revert) {
					for (const auto &ts : inst->track_states()) {
						if (ts.initial_base_value.has_value() &&
						    ts.prop_handle != kInvalidPropHandle) {
							scene_->set_layer_property_base_fast(ts.layer_index, ts.prop_id,
											     *ts.initial_base_value);
							scene_->clear_layer_property_animated_fast(ts.layer_index,
												   ts.prop_id);
						}
					}
				}
			}
			break;
		}
	}

	// Remove finished instances, detach from parents, and trigger `after` steps
	if (!finished_ids_scratch_.empty()) {
		finished_entries_scratch_.clear();
		for (uint64_t fid : finished_ids_scratch_) {
			for (const auto &inst : active_instances_) {
				if (inst->id() == fid) {
					finished_entries_scratch_.emplace_back(fid, inst->is_stopped());
					if (callbacks_.on_clip_finished) {
						callbacks_.on_clip_finished(inst->clip_name(), inst->is_stopped());
					}
					break;
				}
			}
		}

		for (uint64_t fid : finished_ids_scratch_) {
			for (auto &parent_cand : active_instances_) {
				parent_cand->remove_child(fid);
			}
		}

		active_instances_.erase(std::remove_if(active_instances_.begin(), active_instances_.end(),
						       [this](const std::unique_ptr<ClipInstance> &cand) {
							       return std::find(finished_ids_scratch_.begin(),
										finished_ids_scratch_.end(),
										cand->id()) !=
								      finished_ids_scratch_.end();
						       }),
					active_instances_.end());

		finished_ready_scratch_.clear();
		for (const auto &[fid, stopped] : finished_entries_scratch_) {
			action_scheduler_.on_clip_finished(fid, stopped, finished_ready_scratch_);
		}
		for (const auto &ready : finished_ready_scratch_) {
			if (ready.step) {
				execute_action_step(*ready.step, ready.residual_time, ready.action_queue);
			}
		}
	}

	if (!queued_actions_.empty()) {
		drain_ready_queued_actions();
	}

	// 5. Evaluate world matrices and visibility transforms (only if dirty)
	if (scene_->transforms_dirty()) {
		scene_->evaluate_transforms();
	}
}

std::vector<std::string> Animator::active_clip_names() const
{
	std::vector<std::string> names;
	names.reserve(active_instances_.size());
	for (const auto &inst : active_instances_) {
		if (!inst->is_stopped()) {
			names.push_back(inst->clip_name());
		}
	}
	return names;
}

void Animator::collect_active_clips_debug(std::vector<ActiveClipDebugInfo> &out) const
{
	out.clear();
	for (const auto &inst : active_instances_) {
		if (!inst->is_stopped()) {
			out.push_back(ActiveClipDebugInfo{
				inst->clip_name(),
				inst->local_time(),
				inst->own_duration(),
				inst->clip_def().loop,
			});
		}
	}
}

bool Animator::is_clip_active(std::string_view clip_name) const
{
	for (const auto &inst : active_instances_) {
		if (!inst->is_stopped() && inst->clip_name() == clip_name) {
			return true;
		}
	}
	return false;
}

} // namespace naxtv::gc

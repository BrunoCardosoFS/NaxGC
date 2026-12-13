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

#include "core/anim/animator.hpp"

#include <algorithm>

#include "core/anim/interpolator.hpp"

namespace naxgc {

Animator::Animator()
{
	active_instances_.reserve(32);
	prev_animated_handles_.reserve(64);
	curr_animated_handles_.reserve(64);
	ready_steps_scratch_.reserve(16);
	spawns_scratch_.reserve(16);
	next_spawns_scratch_.reserve(16);
	evaluated_props_scratch_.reserve(64);
	finished_ids_scratch_.reserve(16);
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

const ClipDef *Animator::find_clip_def(std::string_view clip_name) const noexcept
{
	auto it = clip_lookup_.find(clip_name);
	return (it != clip_lookup_.end()) ? it->second : nullptr;
}

Result<void> Animator::play(std::string_view clip_name, double start_offset, double speed, TriggerMode mode,
			    std::optional<uint64_t> parent_id)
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
	auto inst = std::make_unique<ClipInstance>(inst_id, *clip_def, *scene_, start_offset, speed, mode, parent_id);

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

Result<void> Animator::run_action(std::string_view action_name)
{
	if (!manifest_ || !scene_) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}

	const auto it = action_lookup_.find(action_name);
	if (it == action_lookup_.end() || !it->second) {
		return Result<void>::err(Error{"NXG-R003", "action '" + std::string(action_name) + "' does not exist"});
	}

	for (const auto &step : *it->second) {
		if (step.delay > 0.0) {
			action_scheduler_.schedule(step);
		} else {
			execute_action_step(step, 0.0);
		}
	}

	return Result<void>::ok();
}

void Animator::execute_action_step(const ActionStepDef &step, double residual_time)
{
	switch (step.type) {
	case ActionStepType::Play:
		play(step.target, residual_time);
		break;
	case ActionStepType::Stop:
		stop(step.target);
		break;
	case ActionStepType::Set:
		apply_state(step.target);
		break;
	case ActionStepType::Call:
		run_action(step.target);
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
		auto child_inst = std::make_unique<ClipInstance>(
			inst_id, *clip_def, *scene_, req.residual_time * req.speed, req.speed, req.mode, req.parent_id);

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

	if (active_instances_.empty() && !action_scheduler_.has_pending() && prev_animated_handles_.empty()) {
		return;
	}

	const double dt = max_dt_.has_value() ? std::clamp(seconds, 0.0, *max_dt_) : std::max(0.0, seconds);

	// 1. Advance delayed action steps
	if (action_scheduler_.has_pending()) {
		action_scheduler_.advance(dt, ready_steps_scratch_);
		for (const auto &ready : ready_steps_scratch_) {
			execute_action_step(ready.step, ready.residual_time);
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

	// Remove finished instances and detach from parents
	if (!finished_ids_scratch_.empty()) {
		if (callbacks_.on_clip_finished) {
			for (uint64_t fid : finished_ids_scratch_) {
				for (const auto &inst : active_instances_) {
					if (inst->id() == fid) {
						callbacks_.on_clip_finished(inst->clip_name(), inst->is_stopped());
						break;
					}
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

bool Animator::is_clip_active(std::string_view clip_name) const
{
	for (const auto &inst : active_instances_) {
		if (!inst->is_stopped() && inst->clip_name() == clip_name) {
			return true;
		}
	}
	return false;
}

} // namespace naxgc

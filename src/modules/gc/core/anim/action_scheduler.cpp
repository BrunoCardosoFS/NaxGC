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

#include "modules/gc/core/anim/action_scheduler.hpp"

#include <algorithm>
#include <utility>

namespace naxtv::gc {

void ActionScheduler::schedule_delay(const ActionStepDef *step, std::string_view action_queue)
{
	if (!step) {
		return;
	}
	pending_steps_.push_back(DelayedActionStep{step, 0, step->delay, step->group, action_queue});
}

void ActionScheduler::schedule_after(const ActionStepDef *step, uint64_t clip_instance_id,
				     std::string_view action_queue)
{
	if (!step) {
		return;
	}
	pending_steps_.push_back(DelayedActionStep{step, clip_instance_id, step->delay, step->group, action_queue});
}

void ActionScheduler::advance(double dt, std::vector<ReadyActionStep> &out_ready)
{
	out_ready.clear();
	if (pending_steps_.empty()) {
		return;
	}

	std::size_t write_idx = 0;
	for (std::size_t i = 0; i < pending_steps_.size(); ++i) {
		if (pending_steps_[i].wait_clip_instance_id != 0) {
			if (write_idx != i) {
				pending_steps_[write_idx] = std::move(pending_steps_[i]);
			}
			++write_idx;
			continue;
		}
		pending_steps_[i].remaining_time -= dt;
		if (pending_steps_[i].remaining_time <= 0.0) {
			out_ready.push_back(ReadyActionStep{pending_steps_[i].step, -pending_steps_[i].remaining_time,
							    pending_steps_[i].action_queue});
		} else {
			if (write_idx != i) {
				pending_steps_[write_idx] = std::move(pending_steps_[i]);
			}
			++write_idx;
		}
	}
	pending_steps_.resize(write_idx);
}

void ActionScheduler::on_clip_finished(uint64_t clip_instance_id, bool stopped, std::vector<ReadyActionStep> &out_ready)
{
	if (pending_steps_.empty() || clip_instance_id == 0) {
		return;
	}

	std::size_t write_idx = 0;
	for (std::size_t i = 0; i < pending_steps_.size(); ++i) {
		if (pending_steps_[i].wait_clip_instance_id == clip_instance_id) {
			if (!stopped) {
				if (pending_steps_[i].remaining_time <= 0.0) {
					out_ready.push_back(ReadyActionStep{pending_steps_[i].step, 0.0,
									    pending_steps_[i].action_queue});
				} else {
					pending_steps_[i].wait_clip_instance_id = 0;
					if (write_idx != i) {
						pending_steps_[write_idx] = std::move(pending_steps_[i]);
					}
					++write_idx;
				}
			}
			continue;
		}
		if (write_idx != i) {
			pending_steps_[write_idx] = std::move(pending_steps_[i]);
		}
		++write_idx;
	}
	pending_steps_.resize(write_idx);
}

void ActionScheduler::cancel_group(std::string_view group) noexcept
{
	if (group.empty() || pending_steps_.empty()) {
		return;
	}
	std::size_t write_idx = 0;
	for (std::size_t i = 0; i < pending_steps_.size(); ++i) {
		if (pending_steps_[i].group == group) {
			continue;
		}
		if (write_idx != i) {
			pending_steps_[write_idx] = std::move(pending_steps_[i]);
		}
		++write_idx;
	}
	pending_steps_.resize(write_idx);
}

void ActionScheduler::cancel_queue(std::string_view queue) noexcept
{
	if (queue.empty() || pending_steps_.empty()) {
		return;
	}
	std::size_t write_idx = 0;
	for (std::size_t i = 0; i < pending_steps_.size(); ++i) {
		if (pending_steps_[i].action_queue == queue) {
			continue;
		}
		if (write_idx != i) {
			pending_steps_[write_idx] = std::move(pending_steps_[i]);
		}
		++write_idx;
	}
	pending_steps_.resize(write_idx);
}

bool ActionScheduler::has_pending_for_queue(std::string_view queue) const noexcept
{
	if (queue.empty()) {
		return false;
	}
	for (const auto &s : pending_steps_) {
		if (s.action_queue == queue) {
			return true;
		}
	}
	return false;
}

} // namespace naxtv::gc

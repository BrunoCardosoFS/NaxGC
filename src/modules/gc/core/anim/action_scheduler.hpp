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
#include <vector>

#include "modules/gc/core/manifest/manifest_types.hpp"

namespace naxtv::gc {

struct ReadyActionStep {
	const ActionStepDef *step{nullptr};
	double residual_time{0.0};
	std::string_view action_queue{};
};

struct DelayedActionStep {
	const ActionStepDef *step{nullptr};
	uint64_t wait_clip_instance_id{0};
	double remaining_time{0.0};
	std::string_view group;
	std::string_view action_queue{};
};

class ActionScheduler {
public:
	ActionScheduler() { pending_steps_.reserve(32); }

	void schedule_delay(const ActionStepDef *step, std::string_view action_queue = {});
	void schedule_after(const ActionStepDef *step, uint64_t clip_instance_id, std::string_view action_queue = {});

	/**
	 * Advances pending timer steps (`wait_clip_instance_id == 0`) by dt and appends steps
	 * that have become due to `out_ready`, along with their residual overshoot time.
	 */
	void advance(double dt, std::vector<ReadyActionStep> &out_ready);

	/**
	 * Notifies the scheduler that a clip instance finished or was stopped.
	 * If `stopped`, steps waiting on `clip_instance_id` are cancelled.
	 * Otherwise, steps with `remaining_time <= 0` are appended to `out_ready` and steps
	 * with `remaining_time > 0` transition to timer countdown.
	 */
	void on_clip_finished(uint64_t clip_instance_id, bool stopped, std::vector<ReadyActionStep> &out_ready);

	/**
	 * Cancels all pending steps belonging to `group`.
	 */
	void cancel_group(std::string_view group) noexcept;

	/**
	 * Cancels all pending steps belonging to `queue`.
	 */
	void cancel_queue(std::string_view queue) noexcept;

	/**
	 * Returns true if any pending step belongs to `queue`.
	 */
	bool has_pending_for_queue(std::string_view queue) const noexcept;

	void clear() noexcept { pending_steps_.clear(); }

	bool has_pending() const noexcept { return !pending_steps_.empty(); }

private:
	std::vector<DelayedActionStep> pending_steps_;
};

} // namespace naxtv::gc

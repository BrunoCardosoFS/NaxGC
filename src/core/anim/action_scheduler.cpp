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

#include "core/anim/action_scheduler.hpp"

#include <algorithm>

namespace naxgc {

void ActionScheduler::schedule(const ActionStepDef &step)
{
	pending_steps_.push_back(DelayedActionStep{step, step.delay});
}

void ActionScheduler::advance(double dt, std::vector<ReadyActionStep> &out_ready)
{
	out_ready.clear();
	if (pending_steps_.empty()) {
		return;
	}

	std::size_t write_idx = 0;
	for (std::size_t i = 0; i < pending_steps_.size(); ++i) {
		pending_steps_[i].remaining_time -= dt;
		if (pending_steps_[i].remaining_time <= 0.0) {
			out_ready.push_back(ReadyActionStep{pending_steps_[i].step, -pending_steps_[i].remaining_time});
		} else {
			if (write_idx != i) {
				pending_steps_[write_idx] = std::move(pending_steps_[i]);
			}
			++write_idx;
		}
	}
	pending_steps_.resize(write_idx);
}

} // namespace naxgc

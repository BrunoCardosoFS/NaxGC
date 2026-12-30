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

#include "modules/gc/core/engine/command_queue.hpp"

#include <algorithm>
#include <utility>

namespace naxtv::gc {

CommandQueue::CommandQueue(std::size_t capacity) noexcept : capacity_(std::max<std::size_t>(1, capacity))
{
	queue_.reserve(std::min<std::size_t>(capacity_, 64));
}

Result<void> CommandQueue::push(Command cmd, bool bypass_capacity)
{
	std::lock_guard<std::mutex> lock(mutex_);

	if (!queue_.empty()) {
		if (auto *new_ctrl = std::get_if<CmdSetControl>(&cmd)) {
			if (auto *tail_ctrl = std::get_if<CmdSetControl>(&queue_.back())) {
				if (tail_ctrl->key == new_ctrl->key) {
					tail_ctrl->value = std::move(new_ctrl->value);
					tail_ctrl->origin = new_ctrl->origin;
					return Result<void>::ok();
				}
			}
		} else if (auto *new_prop = std::get_if<CmdSetProperty>(&cmd)) {
			if (auto *tail_prop = std::get_if<CmdSetProperty>(&queue_.back())) {
				if (tail_prop->path == new_prop->path) {
					tail_prop->value = std::move(new_prop->value);
					tail_prop->origin = new_prop->origin;
					return Result<void>::ok();
				}
			}
		}
	}

	if (!bypass_capacity && queue_.size() >= capacity_) {
		return Result<void>::err(Error{"NXG-R005", "command queue is full"});
	}

	queue_.push_back(std::move(cmd));
	return Result<void>::ok();
}

std::vector<Command> CommandQueue::drain()
{
	std::vector<Command> drained;
	std::lock_guard<std::mutex> lock(mutex_);
	if (!queue_.empty()) {
		drained.swap(queue_);
	}
	return drained;
}

void CommandQueue::drain_into(std::vector<Command> &out)
{
	out.clear();
	std::lock_guard<std::mutex> lock(mutex_);
	if (!queue_.empty()) {
		out.swap(queue_);
	}
}

std::size_t CommandQueue::size() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return queue_.size();
}

} // namespace naxtv::gc

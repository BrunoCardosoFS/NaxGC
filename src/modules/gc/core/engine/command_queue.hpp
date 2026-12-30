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

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

#include "modules/gc/core/engine/engine_types.hpp"
#include "modules/gc/core/manifest/manifest_validator.hpp"
#include "common/util/result.hpp"

namespace naxtv::gc {

constexpr std::size_t kDefaultCommandQueueCapacity = 1024;

struct CmdSetControl {
	std::string key;
	PropertyValue value;
	ChangeOrigin origin{ChangeOrigin::Ui};
};

struct CmdToggleControl {
	std::string key;
	ChangeOrigin origin{ChangeOrigin::Hotkey};
};

struct CmdSetProperty {
	std::string path;
	PropertyValue value;
	ChangeOrigin origin{ChangeOrigin::Ui};
};

struct CmdSetMany {
	std::vector<ControlKeyValue> items;
	ChangeOrigin origin{ChangeOrigin::Ui};
};

struct CmdTake {
	std::vector<ControlKeyValue> items;
	std::string action_name;
	ChangeOrigin origin{ChangeOrigin::WebSocket};
};

struct CmdApplyState {
	std::string state_name;
	ChangeOrigin origin{ChangeOrigin::State};
};

struct CmdRunAction {
	std::string action_name;
	ChangeOrigin origin{ChangeOrigin::Ui};
};

struct CmdPlay {
	std::string clip_name;
};

struct CmdStop {
	std::string clip_name;
};

struct CmdApplyLoadedTemplate {
	std::shared_ptr<const LoadedTemplate> tpl;
	std::shared_ptr<void> prepared_assets;
	std::filesystem::path directory;
	std::vector<Diagnostic> warnings;
	PersistedControlsByTemplate persisted_by_template;
	bool preserve_current_controls{false};
	uint64_t request_id{0};
};

struct CmdReportTemplateError {
	std::vector<Diagnostic> errors;
	uint64_t request_id{0};
};

struct CmdClearTemplate {
	uint64_t request_id{0};
};

struct CmdResetOnShow {};

struct CmdResetControls {
	ChangeOrigin origin{ChangeOrigin::Ui};
};

using Command = std::variant<CmdSetControl, CmdToggleControl, CmdSetProperty, CmdSetMany, CmdTake, CmdApplyState,
			     CmdRunAction, CmdPlay, CmdStop, CmdApplyLoadedTemplate, CmdReportTemplateError,
			     CmdClearTemplate, CmdResetOnShow, CmdResetControls>;

/**
 * Thread-safe bounded MPSC command queue.
 * Coalesces consecutive trailing Set commands targeting the exact same key/path,
 * never reordering across actions or other commands.
 */
class CommandQueue {
public:
	explicit CommandQueue(std::size_t capacity = kDefaultCommandQueueCapacity) noexcept;

	Result<void> push(Command cmd, bool bypass_capacity = false);
	std::vector<Command> drain();
	void drain_into(std::vector<Command> &out);

	std::size_t size() const;
	std::size_t capacity() const noexcept { return capacity_; }

private:
	std::size_t capacity_{kDefaultCommandQueueCapacity};
	mutable std::mutex mutex_;
	std::vector<Command> queue_;
};

} // namespace naxtv::gc

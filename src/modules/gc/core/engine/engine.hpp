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

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>

#include "modules/gc/core/anim/animator.hpp"
#include "modules/gc/core/engine/command_queue.hpp"
#include "modules/gc/core/engine/engine_types.hpp"
#include "modules/gc/core/manifest/manifest_validator.hpp"
#include "modules/gc/core/scene/scene.hpp"
#include "common/util/result.hpp"

namespace naxtv::gc {

class SharedTemplateLoader;

/**
 * Single public API surface for UI, WebSocket, hotkeys, and hot reload.
 * All external mutations enqueue Commands that execute deterministically at the start of `tick()`,
 * on the graphics thread. State reads use immutable Snapshots published on change.
 */
class Engine : public std::enable_shared_from_this<Engine> {
public:
	using TemplatePrepareHook = std::function<std::shared_ptr<void>(const LoadedTemplate &)>;
	using TemplateAppliedHook =
		std::function<void(std::shared_ptr<const LoadedTemplate>, std::shared_ptr<void>, Scene &)>;
	using ClockProvider = std::function<std::time_t()>;

	explicit Engine(std::size_t queue_capacity = kDefaultCommandQueueCapacity);
	~Engine();

	Engine(const Engine &) = delete;
	Engine &operator=(const Engine &) = delete;
	Engine(Engine &&) = delete;
	Engine &operator=(Engine &&) = delete;

	// --- Template lifecycle (thread-safe) ---
	Result<void> load_template(const std::filesystem::path &dir, PersistedControlsByTemplate persisted = {},
				   bool preserve_current_controls = false);
	Result<void> reload_template();
	void clear_template();

	/**
	 * Blocks until the background loader finishes all currently pending template loads.
	 * Intended for deterministic unit testing.
	 */
	void wait_for_pending_loads();

	bool is_loading_template() const noexcept;
	TemplateInfo template_info() const;
	std::shared_ptr<const LoadedTemplate> active_template() const;

	// --- Values / properties (thread-safe) ---
	Result<void> set_control(std::string_view key, PropertyValue value, ChangeOrigin origin = ChangeOrigin::Ui);
	Result<void> toggle_control(std::string_view key, ChangeOrigin origin = ChangeOrigin::Hotkey);
	Result<void> set_property(std::string_view path, PropertyValue value, ChangeOrigin origin = ChangeOrigin::Ui);
	Result<void> set_many(const std::vector<ControlKeyValue> &items, ChangeOrigin origin = ChangeOrigin::Ui);
	Result<void> take(const std::vector<ControlKeyValue> &items, std::string_view action_name,
			  ChangeOrigin origin = ChangeOrigin::WebSocket);
	Result<void> apply_state(std::string_view state_name, ChangeOrigin origin = ChangeOrigin::State);
	Result<void> reset_controls(ChangeOrigin origin = ChangeOrigin::Ui);

	// --- Animation (thread-safe) ---
	Result<void> run_action(std::string_view action_name, ChangeOrigin origin = ChangeOrigin::Ui);
	Result<void> play(std::string_view clip_name);
	Result<void> stop(std::string_view clip_name);
	void request_reset_on_show();

	// --- Reading & events (thread-safe) ---
	std::shared_ptr<const Snapshot> snapshot() const;
	void subscribe(EventSink *sink);
	void unsubscribe(EventSink *sink);

	// --- Graphics-thread loop (obs/ & test drivers only) ---
	void set_template_prepare_hook(TemplatePrepareHook hook);
	void set_template_applied_hook(TemplateAppliedHook hook);
	void set_clock_provider(ClockProvider provider);
	void tick(float seconds);

	uint64_t tick_count() const noexcept { return tick_count_.load(std::memory_order_relaxed); }

	Scene &scene() noexcept { return scene_; }
	const Scene &scene() const noexcept { return scene_; }
	const Animator &animator() const noexcept { return animator_; }

private:
	friend class SharedTemplateLoader;

	struct LoadRequest {
		uint64_t request_id{0};
		std::filesystem::path dir;
		PersistedControlsByTemplate persisted;
		bool preserve_current_controls{false};
	};

	void process_load_request(LoadRequest req);
	void mark_load_finished(uint64_t req_id);
	void publish_snapshot_unlocked();
	void apply_loaded_template(CmdApplyLoadedTemplate &cmd);
	void clear_active_template_on_tick();
	void apply_control_in_tick(std::string_view key, PropertyValue val, ChangeOrigin origin, bool evaluate_now);
	void apply_property_in_tick(std::string_view path, PropertyValue val, ChangeOrigin origin, bool evaluate_now);
	void sync_controls_for_property(std::string_view path, const PropertyValue &val, ChangeOrigin origin);
	void sync_controls_for_state(std::string_view state_name, ChangeOrigin origin,
				     std::string_view skip_control_key = {});
	void reset_controls_in_tick(ChangeOrigin origin);
	void commit_controls_in_tick(const ActionStepDef &step);
	void update_clock_layers_in_tick();
	void emit_event(EngineEvent ev);
	void dispatch_pending_events();

	Result<PropertyValue> validate_control_value(const Manifest &manifest, std::string_view key,
						     PropertyValue value) const;
	Result<PropertyValue> validate_property_value(const Manifest &manifest, std::string_view path,
						      PropertyValue value) const;

	// Graphics-thread-only state
	std::shared_ptr<const LoadedTemplate> active_template_;
	std::filesystem::path active_directory_;
	Scene scene_;
	Animator animator_;
	TemplateAppliedHook template_applied_hook_;
	uint64_t tick_index_{0};
	uint64_t template_generation_{0};
	uint64_t min_valid_request_id_{1};
	bool snapshot_dirty_{false};
	ChangeOrigin current_state_origin_{ChangeOrigin::Action};
	std::vector<EngineEvent> pending_events_;
	std::vector<EngineEvent> dispatch_events_scratch_;
	std::vector<EventSink *> sinks_copy_scratch_;
	std::vector<Command> drained_commands_;

	std::atomic<uint64_t> tick_count_{0};
	std::time_t last_clock_epoch_sec_{-1};
	uint64_t last_clock_provider_gen_{0};

	// Optional clock override for deterministic testing
	std::atomic<bool> has_custom_clock_{false};
	std::atomic<uint64_t> clock_provider_gen_{0};
	mutable std::mutex clock_mutex_;
	ClockProvider clock_provider_;

	// Thread-safe queue
	CommandQueue queue_;

	// Shared published state (short mutex for shared_ptr copies and metadata)
	mutable std::mutex state_mutex_;
	std::shared_ptr<const LoadedTemplate> published_template_;
	std::shared_ptr<const Snapshot> published_snapshot_;
	std::filesystem::path last_requested_directory_;

	// Optional off-thread asset preparation hook (invoked on shared worker)
	mutable std::mutex prepare_hook_mutex_;
	TemplatePrepareHook template_prepare_hook_;

	// Event subscribers
	mutable std::mutex sinks_mutex_;
	std::vector<EventSink *> sinks_;

	// Per-instance load tracking backed by shared worker thread
	std::shared_ptr<SharedTemplateLoader> shared_loader_;
	mutable std::mutex load_mutex_;
	std::condition_variable idle_cv_;
	std::optional<LoadRequest> pending_request_;
	std::atomic<uint64_t> next_request_id_{0};
	uint64_t active_worker_request_id_{0};
	bool cancelled_{false};
};

} // namespace naxtv::gc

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

#include "modules/gc/obs/gc_source.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <obs-module.h>

#include "modules/gc/core/engine/engine.hpp"
#include "modules/gc/core/manifest/manifest_validator.hpp"
#include "modules/gc/obs/hotkeys.hpp"
#include "modules/gc/obs/settings.hpp"
#include "modules/gc/obs/source_registry.hpp"
#include "modules/gc/render/rasterizer_svg.hpp"
#include "modules/gc/render/rasterizer_text.hpp"
#include "modules/gc/render/renderer.hpp"

namespace naxtv::gc {

namespace {

constexpr uint32_t kDefaultWidth = 1920;
constexpr uint32_t kDefaultHeight = 1080;

const char *change_origin_label(ChangeOrigin origin) noexcept
{
	switch (origin) {
	case ChangeOrigin::Ui:
		return "ui";
	case ChangeOrigin::WebSocket:
		return "ws";
	case ChangeOrigin::Action:
		return "action";
	case ChangeOrigin::State:
		return "state";
	case ChangeOrigin::Hotkey:
		return "hotkey";
	case ChangeOrigin::System:
		return "system";
	}
	return "system";
}

const char *layer_type_label(LayerType type) noexcept
{
	switch (type) {
	case LayerType::Svg:
		return "svg";
	case LayerType::Text:
		return "text";
	case LayerType::Image:
		return "image";
	}
	return "unknown";
}

class PerfAccumulator {
public:
	void reset() noexcept
	{
		has_published_ = false;
		window_start_ = std::chrono::steady_clock::time_point{};
		tick_count_ = 0;
		tick_dt_sum_ = 0.0;
		tick_ms_sum_ = 0.0;
		tick_ms_max_ = 0.0;
		render_count_ = 0;
		render_ms_sum_ = 0.0;
		render_ms_max_ = 0.0;
		rerasters_window_ = 0;
		total_rerasters_ = 0;
		pub_fps_ = 0.0;
		pub_tick_avg_ms_ = 0.0;
		pub_tick_max_ms_ = 0.0;
		pub_render_avg_ms_ = 0.0;
		pub_render_max_ms_ = 0.0;
		pub_rerasters_per_sec_ = 0.0;
	}

	void record_tick(float dt_seconds, double tick_ms) noexcept
	{
		if (window_start_.time_since_epoch().count() == 0) {
			window_start_ = std::chrono::steady_clock::now();
		}
		++tick_count_;
		tick_dt_sum_ += static_cast<double>(std::max(0.0f, dt_seconds));
		tick_ms_sum_ += tick_ms;
		tick_ms_max_ = std::max(tick_ms_max_, tick_ms);
	}

	void record_render(double render_ms, std::size_t rerastered_count) noexcept
	{
		const auto now = std::chrono::steady_clock::now();
		if (window_start_.time_since_epoch().count() == 0) {
			window_start_ = now;
		}
		++render_count_;
		render_ms_sum_ += render_ms;
		render_ms_max_ = std::max(render_ms_max_, render_ms);
		rerasters_window_ += rerastered_count;
		total_rerasters_ += rerastered_count;

		const double elapsed_s = std::chrono::duration<double>(now - window_start_).count();
		if (elapsed_s >= 1.0) {
			pub_fps_ = (tick_dt_sum_ > 1e-6) ? (static_cast<double>(tick_count_) / tick_dt_sum_) : 0.0;
			pub_tick_avg_ms_ = (tick_count_ > 0) ? (tick_ms_sum_ / static_cast<double>(tick_count_)) : 0.0;
			pub_tick_max_ms_ = tick_ms_max_;
			pub_render_avg_ms_ = (render_count_ > 0) ? (render_ms_sum_ / static_cast<double>(render_count_))
								 : 0.0;
			pub_render_max_ms_ = render_ms_max_;
			pub_rerasters_per_sec_ = static_cast<double>(rerasters_window_) / elapsed_s;
			has_published_ = true;

			window_start_ = now;
			tick_count_ = 0;
			tick_dt_sum_ = 0.0;
			tick_ms_sum_ = 0.0;
			tick_ms_max_ = 0.0;
			render_count_ = 0;
			render_ms_sum_ = 0.0;
			render_ms_max_ = 0.0;
			rerasters_window_ = 0;
		}
	}

	void fill_metrics(DebugFrameMetrics &out) const noexcept
	{
		if (has_published_) {
			out.animator_fps = pub_fps_;
			out.tick_avg_ms = pub_tick_avg_ms_;
			out.tick_max_ms = pub_tick_max_ms_;
			out.render_avg_ms = pub_render_avg_ms_;
			out.render_max_ms = pub_render_max_ms_;
			out.rerasters_per_sec = pub_rerasters_per_sec_;
		} else {
			out.animator_fps = (tick_dt_sum_ > 1e-6) ? (static_cast<double>(tick_count_) / tick_dt_sum_)
								 : 0.0;
			out.tick_avg_ms = (tick_count_ > 0) ? (tick_ms_sum_ / static_cast<double>(tick_count_)) : 0.0;
			out.tick_max_ms = tick_ms_max_;
			out.render_avg_ms = (render_count_ > 0) ? (render_ms_sum_ / static_cast<double>(render_count_))
								: 0.0;
			out.render_max_ms = render_ms_max_;
			const double elapsed_s = (window_start_.time_since_epoch().count() == 0)
							 ? 0.0
							 : std::chrono::duration<double>(
								   std::chrono::steady_clock::now() - window_start_)
								   .count();
			out.rerasters_per_sec =
				(elapsed_s > 0.05) ? (static_cast<double>(rerasters_window_) / elapsed_s) : 0.0;
		}
		out.total_rerasters = total_rerasters_;
	}

private:
	bool has_published_{false};
	std::chrono::steady_clock::time_point window_start_{};
	uint64_t tick_count_{0};
	double tick_dt_sum_{0.0};
	double tick_ms_sum_{0.0};
	double tick_ms_max_{0.0};
	uint64_t render_count_{0};
	double render_ms_sum_{0.0};
	double render_ms_max_{0.0};
	uint64_t rerasters_window_{0};
	uint64_t total_rerasters_{0};

	double pub_fps_{0.0};
	double pub_tick_avg_ms_{0.0};
	double pub_tick_max_ms_{0.0};
	double pub_render_avg_ms_{0.0};
	double pub_render_max_ms_{0.0};
	double pub_rerasters_per_sec_{0.0};
};

struct StatusSummary {
	std::string text;
	enum obs_text_info_type info_type { OBS_TEXT_INFO_NORMAL };
};

StatusSummary build_loaded_summary(const Manifest &m, const std::vector<Diagnostic> &warns)
{
	StatusSummary summary;
	summary.text = "Loaded: " + m.meta.name + " (" + m.meta.id + ") — " + std::to_string(m.canvas.width) + "x" +
		       std::to_string(m.canvas.height) + ", " + std::to_string(m.layers.size()) + " layer(s), " +
		       std::to_string(m.animations.size()) + " clip(s)";
	if (warns.empty()) {
		summary.info_type = OBS_TEXT_INFO_NORMAL;
	} else {
		summary.info_type = OBS_TEXT_INFO_WARNING;
		summary.text += "\nWarnings (" + std::to_string(warns.size()) + "):";
		for (const auto &w : warns) {
			summary.text += "\n• " + w.format();
		}
	}
	return summary;
}

StatusSummary build_error_summary(const std::vector<Diagnostic> &errs, const LoadedTemplate *fallback_template)
{
	StatusSummary summary;
	summary.info_type = OBS_TEXT_INFO_ERROR;
	summary.text = "Template validation failed (" + std::to_string(errs.size()) + " error(s)):";
	for (const auto &e : errs) {
		summary.text += "\n• " + e.format();
	}
	if (fallback_template != nullptr) {
		summary.text +=
			"\n(Keeping previously loaded template '" + fallback_template->manifest.meta.name + "')";
	}
	return summary;
}

StatusSummary build_status_summary(const TemplateLoadResult &res, const LoadedTemplate *fallback_template)
{
	if (res.is_ok() && res.loaded.has_value()) {
		return build_loaded_summary(res.loaded->manifest, res.warnings());
	}
	return build_error_summary(res.errors(), fallback_template);
}

struct SourceSharedState {
	obs_weak_source_t *weak_source{nullptr};
	std::shared_ptr<Engine> engine;
	SourceHotkeys hotkeys;
	std::shared_ptr<SourceRecord> registry_record;

	mutable std::mutex mutex;
	bool destroyed{false};
	PersistedControlsByTemplate persisted_controls;
	std::string status_text{"No template folder selected."};
	enum obs_text_info_type status_info_type { OBS_TEXT_INFO_NORMAL };
	std::string last_evaluated_path;
	std::string pending_template_path_sync;
	std::atomic<bool> persist_sync_scheduled{false};
	std::atomic<bool> status_sync_scheduled{false};
	std::atomic<bool> template_path_sync_scheduled{false};
	std::atomic<bool> verbose_logging{false};

	~SourceSharedState()
	{
		if (weak_source) {
			obs_weak_source_release(weak_source);
			weak_source = nullptr;
		}
	}
};

struct UiSyncTask {
	std::weak_ptr<SourceSharedState> state;
	std::shared_ptr<const LoadedTemplate> tpl;
	bool sync_hotkeys{false};
	bool register_fonts{false};
	bool sync_status{false};
	bool sync_persisted{false};
	bool sync_template_path{false};
};

void run_ui_sync_task(void *param)
{
	std::unique_ptr<UiSyncTask> task(static_cast<UiSyncTask *>(param));
	if (!task) {
		return;
	}
	try {
		auto shared = task->state.lock();
		if (!shared) {
			return;
		}

		std::string status_copy;
		std::string template_path_copy;
		PersistedControlsByTemplate map_copy;
		bool do_status = task->sync_status;
		bool do_persisted = task->sync_persisted;
		bool do_template_path = task->sync_template_path;
		{
			std::lock_guard<std::mutex> lock(shared->mutex);
			if (shared->destroyed) {
				return;
			}
			if (shared->status_sync_scheduled.exchange(false, std::memory_order_acq_rel)) {
				do_status = true;
			}
			if (shared->persist_sync_scheduled.exchange(false, std::memory_order_acq_rel)) {
				do_persisted = true;
			}
			if (shared->template_path_sync_scheduled.exchange(false, std::memory_order_acq_rel)) {
				do_template_path = true;
			}
			if (do_status) {
				status_copy = shared->status_text;
			}
			if (do_persisted) {
				map_copy = shared->persisted_controls;
			}
			if (do_template_path) {
				template_path_copy = shared->pending_template_path_sync;
			}
		}

		if (task->register_fonts && task->tpl) {
			TextRasterizer::register_fonts_on_ui(*task->tpl);
		}

		if (do_status || do_persisted || do_template_path || task->sync_hotkeys) {
			obs_source_t *src = shared->weak_source ? obs_weak_source_get_source(shared->weak_source)
								: nullptr;
			if (!src) {
				return;
			}

			if (do_status || do_persisted || do_template_path) {
				obs_data_t *settings = obs_source_get_settings(src);
				if (settings) {
					if (do_template_path) {
						obs_data_set_string(settings, "template_path",
								    template_path_copy.c_str());
					}
					if (do_status) {
						obs_data_set_string(settings, "template_status", status_copy.c_str());
					}
					if (do_persisted) {
						save_persisted_controls(settings, map_copy);
					}
					obs_data_release(settings);
				}
			}

			if (task->sync_hotkeys) {
				const Manifest *manifest = task->tpl ? &task->tpl->manifest : nullptr;
				shared->hotkeys.sync_from_manifest(src, manifest, shared->engine);
			}
			obs_source_release(src);
		}
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in UI sync task: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in UI sync task");
	}
}

class SourceEngineSink final : public EventSink {
public:
	explicit SourceEngineSink(std::shared_ptr<SourceSharedState> shared) : shared_(std::move(shared)) {}

	void on_engine_event(const EngineEvent &event) override
	{
		if (!shared_) {
			return;
		}
		try {
			std::visit(
				[this](const auto &ev) {
					using T = std::decay_t<decltype(ev)>;
					if constexpr (std::is_same_v<T, TemplateLoadedEvent>) {
						handle_template_loaded(ev);
					} else if constexpr (std::is_same_v<T, TemplateErrorEvent>) {
						handle_template_error(ev);
					} else if constexpr (std::is_same_v<T, StateChangedEvent>) {
						handle_state_changed(ev);
					} else if constexpr (std::is_same_v<T, ClipStartedEvent>) {
						if (shared_->verbose_logging.load(std::memory_order_relaxed)) {
							if (ev.parent.has_value()) {
								blog(LOG_INFO,
								     "[NaxTV][GC][Verbose] Clip started: '%s' (parent='%s')",
								     ev.clip.c_str(), ev.parent->c_str());
							} else {
								blog(LOG_INFO, "[NaxTV][GC][Verbose] Clip started: '%s'",
								     ev.clip.c_str());
							}
						}
					} else if constexpr (std::is_same_v<T, ClipFinishedEvent>) {
						if (shared_->verbose_logging.load(std::memory_order_relaxed)) {
							blog(LOG_INFO, "[NaxTV][GC][Verbose] Clip finished: '%s' (%s)",
							     ev.clip.c_str(),
							     ev.reason == ClipFinishReason::Stopped ? "stopped"
												    : "end");
						}
					}
				},
				event);
		} catch (const std::exception &ex) {
			blog(LOG_ERROR, "[NaxTV][GC] Exception handling engine event: %s", ex.what());
		} catch (...) {
			blog(LOG_ERROR, "[NaxTV][GC] Unknown exception handling engine event");
		}
	}

private:
	void handle_template_loaded(const TemplateLoadedEvent &ev)
	{
		for (const auto &w : ev.warnings) {
			blog(LOG_WARNING, "[NaxTV][GC] %s", w.format().c_str());
		}

		const auto tpl = shared_->engine ? shared_->engine->active_template() : nullptr;
		const auto snap = shared_->engine ? shared_->engine->snapshot() : nullptr;

		{
			std::lock_guard<std::mutex> lock(shared_->mutex);
			if (shared_->destroyed) {
				return;
			}
			if (tpl) {
				const StatusSummary summary = build_loaded_summary(tpl->manifest, ev.warnings);
				shared_->status_text = summary.text;
				shared_->status_info_type = summary.info_type;
			}
			if (snap && !ev.template_id.empty()) {
				shared_->persisted_controls[ev.template_id] = snap->controls;
				shared_->persist_sync_scheduled.store(true, std::memory_order_relaxed);
			}
			shared_->status_sync_scheduled.store(true, std::memory_order_relaxed);
		}

		if (shared_->registry_record) {
			SourceRegistry::instance().update_diagnostics(shared_->registry_record->instance_id, {},
								      ev.warnings);
		}

		if (tpl && shared_->engine) {
			const auto info = shared_->engine->template_info();
			if (!info.directory.empty()) {
				SourceRegistry::instance().remember_loaded_template(info.directory,
										    tpl->manifest.meta.id,
										    tpl->manifest.meta.name,
										    tpl->manifest.meta.version);
			}
		}

		if (tpl) {
			const Manifest &m = tpl->manifest;
			blog(LOG_INFO, "[NaxTV][GC] Template loaded: '%s' (id=%s, canvas=%ux%u, layers=%zu, clips=%zu)",
			     m.meta.name.c_str(), m.meta.id.c_str(), m.canvas.width, m.canvas.height, m.layers.size(),
			     m.animations.size());
			if (shared_->verbose_logging.load(std::memory_order_relaxed)) {
				blog(LOG_INFO, "[NaxTV][GC][Verbose] Template generation=%llu active (warnings=%zu)",
				     static_cast<unsigned long long>(ev.generation), ev.warnings.size());
			}
		}

		auto *task = new UiSyncTask{shared_, tpl, true, true, true, true};
		obs_queue_task(OBS_TASK_UI, &run_ui_sync_task, task, false);
	}

	void handle_template_error(const TemplateErrorEvent &ev)
	{
		for (const auto &e : ev.errors) {
			blog(LOG_ERROR, "[NaxTV][GC] %s", e.format().c_str());
		}

		const auto fallback = shared_->engine ? shared_->engine->active_template() : nullptr;
		const StatusSummary summary = build_error_summary(ev.errors, fallback.get());

		if (fallback) {
			blog(LOG_WARNING, "[NaxTV][GC] Failed to load new template; keeping active template '%s'",
			     fallback->manifest.meta.id.c_str());
		}

		bool need_task = false;
		{
			std::lock_guard<std::mutex> lock(shared_->mutex);
			if (shared_->destroyed) {
				return;
			}
			shared_->status_text = summary.text;
			shared_->status_info_type = summary.info_type;
			need_task = !shared_->status_sync_scheduled.exchange(true, std::memory_order_acq_rel);
		}

		if (shared_->registry_record) {
			SourceRegistry::instance().update_diagnostics(shared_->registry_record->instance_id, ev.errors,
								      {});
		}

		if (need_task) {
			auto *task = new UiSyncTask{shared_, nullptr, false, false, true, false};
			obs_queue_task(OBS_TASK_UI, &run_ui_sync_task, task, false);
		}
	}

	void handle_state_changed(const StateChangedEvent &ev)
	{
		if (shared_->verbose_logging.load(std::memory_order_relaxed)) {
			blog(LOG_INFO, "[NaxTV][GC][Verbose] State changed: key='%s' path='%s' origin=%s", ev.key.c_str(),
			     ev.path.c_str(), change_origin_label(ev.origin));
		}
		if (ev.key.empty() || !shared_->engine) {
			return;
		}
		const auto tpl = shared_->engine->active_template();
		if (!tpl || tpl->manifest.meta.id.empty()) {
			return;
		}

		bool schedule_sync = false;
		{
			std::lock_guard<std::mutex> lock(shared_->mutex);
			if (shared_->destroyed) {
				return;
			}
			shared_->persisted_controls[tpl->manifest.meta.id][ev.key] = ev.value;
			schedule_sync = !shared_->persist_sync_scheduled.exchange(true, std::memory_order_acq_rel);
		}

		if (schedule_sync) {
			auto *task = new UiSyncTask{shared_, nullptr, false, false, false, true};
			obs_queue_task(OBS_TASK_UI, &run_ui_sync_task, task, false);
		}
	}

	std::shared_ptr<SourceSharedState> shared_;
};

} // namespace

struct GcSource {
	obs_source_t *source{nullptr};

	std::atomic<uint32_t> width{kDefaultWidth};
	std::atomic<uint32_t> height{kDefaultHeight};
	std::string template_path;
	std::atomic<bool> reset_on_show{false};
	std::atomic<bool> debug_overlay{false};
	bool debug_overlay_was_active_{false};

	std::shared_ptr<SourceSharedState> shared;
	std::unique_ptr<SourceEngineSink> event_sink;
	Renderer renderer;
	PerfAccumulator perf_;
	std::vector<ActiveClipDebugInfo> active_clips_scratch_;

	explicit GcSource(obs_source_t *src) : source(src), shared(std::make_shared<SourceSharedState>())
	{
		shared->weak_source = obs_source_get_weak_source(src);
		shared->engine = std::make_shared<Engine>();
		event_sink = std::make_unique<SourceEngineSink>(shared);
		active_clips_scratch_.reserve(32);
	}
};

static void on_source_renamed(void *data, calldata_t *cd)
{
	try {
		auto *context = static_cast<GcSource *>(data);
		if (!context || !context->shared || !context->shared->registry_record) {
			return;
		}
		const char *new_name = nullptr;
		if (calldata_get_string(cd, "new_name", &new_name) && new_name) {
			SourceRegistry::instance().update_name(context->shared->registry_record->instance_id, new_name);
		}
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in on_source_renamed: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in on_source_renamed");
	}
}

static const char *gc_source_get_name(void *type_data)
{
	UNUSED_PARAMETER(type_data);
	return "NaxTV GC";
}

static void gc_source_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "template_path", "");
	obs_data_set_default_string(settings, "template_status", "No template folder selected.");
	obs_data_set_default_int(settings, "width", static_cast<long long>(kDefaultWidth));
	obs_data_set_default_int(settings, "height", static_cast<long long>(kDefaultHeight));
	obs_data_set_default_bool(settings, "reset_on_show", false);
	obs_data_set_default_bool(settings, "debug_overlay", false);
	obs_data_set_default_bool(settings, "verbose_logging", false);
}

static bool on_template_path_modified(void *priv, obs_properties_t *props, obs_property_t *property,
				      obs_data_t *settings)
{
	UNUSED_PARAMETER(property);
	obs_property_t *status_prop = obs_properties_get(props, "template_status");
	if (!status_prop || !settings) {
		return false;
	}

	auto *context = static_cast<GcSource *>(priv);
	const char *raw_path = obs_data_get_string(settings, "template_path");
	const std::string path_str = raw_path ? raw_path : "";

	if (path_str.empty()) {
		obs_data_set_string(settings, "template_status", "No template folder selected.");
		obs_property_text_set_info_type(status_prop, OBS_TEXT_INFO_NORMAL);
		return true;
	}

	if (context && context->shared) {
		std::lock_guard<std::mutex> lock(context->shared->mutex);
		if (path_str == context->shared->last_evaluated_path) {
			obs_data_set_string(settings, "template_status", context->shared->status_text.c_str());
			obs_property_text_set_info_type(status_prop, context->shared->status_info_type);
			return true;
		}
	}

	try {
		const std::filesystem::path fs_path = std::filesystem::u8path(path_str.begin(), path_str.end());
		const TemplateLoadResult res = load_template_package(fs_path);
		const auto fallback = (context && context->shared && context->shared->engine)
					      ? context->shared->engine->active_template()
					      : nullptr;
		const StatusSummary summary = build_status_summary(res, fallback.get());
		obs_data_set_string(settings, "template_status", summary.text.c_str());
		obs_property_text_set_info_type(status_prop, summary.info_type);
	} catch (const std::exception &ex) {
		const std::string msg = std::string("NXG-E003: unexpected error reading template: ") + ex.what();
		obs_data_set_string(settings, "template_status", msg.c_str());
		obs_property_text_set_info_type(status_prop, OBS_TEXT_INFO_ERROR);
	} catch (...) {
		obs_data_set_string(settings, "template_status", "NXG-E003: unexpected error reading template");
		obs_property_text_set_info_type(status_prop, OBS_TEXT_INFO_ERROR);
	}

	return true;
}

static obs_properties_t *gc_source_get_properties(void *data)
{
	obs_properties_t *props = obs_properties_create();
	try {
		auto *context = static_cast<GcSource *>(data);

		obs_property_t *path_prop = obs_properties_add_path(props, "template_path", "Template Folder",
								    OBS_PATH_DIRECTORY, nullptr, nullptr);
		obs_property_set_modified_callback2(path_prop, on_template_path_modified, context);

		obs_property_t *status_prop =
			obs_properties_add_text(props, "template_status", "Template Status", OBS_TEXT_INFO);
		obs_property_text_set_info_word_wrap(status_prop, true);
		if (context && context->shared) {
			std::lock_guard<std::mutex> lock(context->shared->mutex);
			obs_property_text_set_info_type(status_prop, context->shared->status_info_type);
		}

		obs_properties_add_int(props, "width", "Width", 100, 7680, 1);
		obs_properties_add_int(props, "height", "Height", 100, 4320, 1);
		obs_properties_add_bool(props, "reset_on_show", "Reset animation on show");
		obs_properties_add_bool(props, "debug_overlay", "Show debug overlay");
		obs_properties_add_bool(props, "verbose_logging", "Verbose logging");
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in get_properties: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in get_properties");
	}
	return props;
}

static void gc_source_update(void *data, obs_data_t *settings)
{
	try {
		auto *context = static_cast<GcSource *>(data);
		if (!context || !settings || !context->shared || !context->shared->engine) {
			return;
		}

		const char *path = obs_data_get_string(settings, "template_path");
		const std::string new_path = path ? path : "";
		context->template_path = new_path;

		const auto w = static_cast<uint32_t>(obs_data_get_int(settings, "width"));
		const auto h = static_cast<uint32_t>(obs_data_get_int(settings, "height"));
		const uint32_t new_w = (w > 0) ? w : kDefaultWidth;
		const uint32_t new_h = (h > 0) ? h : kDefaultHeight;
		const bool new_reset = obs_data_get_bool(settings, "reset_on_show");
		const bool new_debug_overlay = obs_data_get_bool(settings, "debug_overlay");
		const bool new_verbose = obs_data_get_bool(settings, "verbose_logging");
		context->width.store(new_w, std::memory_order_relaxed);
		context->height.store(new_h, std::memory_order_relaxed);
		context->reset_on_show.store(new_reset, std::memory_order_relaxed);
		context->debug_overlay.store(new_debug_overlay, std::memory_order_relaxed);
		context->shared->verbose_logging.store(new_verbose, std::memory_order_relaxed);

		if (context->shared->registry_record) {
			SourceRegistry::instance().update_template_path(context->shared->registry_record->instance_id,
									new_path);
		}

		bool path_changed = false;
		PersistedControlsByTemplate persisted_copy;
		{
			std::lock_guard<std::mutex> lock(context->shared->mutex);
			if (new_path.empty()) {
				path_changed = !context->shared->last_evaluated_path.empty();
				context->shared->last_evaluated_path.clear();
				context->shared->status_text = "No template folder selected.";
				context->shared->status_info_type = OBS_TEXT_INFO_NORMAL;
			} else if (new_path != context->shared->last_evaluated_path) {
				path_changed = true;
				context->shared->last_evaluated_path = new_path;
				context->shared->status_text = "Loading template...";
				context->shared->status_info_type = OBS_TEXT_INFO_NORMAL;
				persisted_copy = context->shared->persisted_controls;
			}
		}

		if (new_path.empty()) {
			obs_data_set_string(settings, "template_status", "No template folder selected.");
			if (path_changed) {
				context->shared->engine->clear_template();
				context->shared->hotkeys.clear();
			}
			if (context->shared->registry_record) {
				SourceRegistry::instance().update_diagnostics(
					context->shared->registry_record->instance_id, {}, {});
			}
		} else {
			const std::filesystem::path fs_path = std::filesystem::u8path(new_path.begin(), new_path.end());
			SourceRegistry::instance().remember_template_path(fs_path);
			if (path_changed) {
				obs_data_set_string(settings, "template_status", "Loading template...");
				context->shared->engine->load_template(fs_path, std::move(persisted_copy), false);
			}
		}

		blog(LOG_INFO,
		     "[NaxTV][GC] Source updated: %ux%u, template='%s', reset_on_show=%s, debug_overlay=%s, verbose=%s",
		     new_w, new_h, context->template_path.c_str(), new_reset ? "true" : "false",
		     new_debug_overlay ? "true" : "false", new_verbose ? "true" : "false");
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in source update: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in source update");
	}
}

static void gc_source_save(void *data, obs_data_t *settings)
{
	try {
		auto *context = static_cast<GcSource *>(data);
		if (!context || !settings || !context->shared) {
			return;
		}

		PersistedControlsByTemplate map_copy;
		const auto tpl = context->shared->engine ? context->shared->engine->active_template() : nullptr;
		const auto snap = context->shared->engine ? context->shared->engine->snapshot() : nullptr;
		{
			std::lock_guard<std::mutex> lock(context->shared->mutex);
			if (tpl && snap && !tpl->manifest.meta.id.empty()) {
				context->shared->persisted_controls[tpl->manifest.meta.id] = snap->controls;
			}
			map_copy = context->shared->persisted_controls;
		}
		save_persisted_controls(settings, map_copy);
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in source save: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in source save");
	}
}

static void *gc_source_create(obs_data_t *settings, obs_source_t *source)
{
	try {
		auto context = std::make_unique<GcSource>(source);

		{
			std::lock_guard<std::mutex> lock(context->shared->mutex);
			context->shared->persisted_controls = load_persisted_controls(settings);
		}

		GcSource *raw_ctx = context.get();
		std::weak_ptr<SourceSharedState> weak_shared_for_log = context->shared;
		context->renderer.set_reraster_log_callback([weak_shared_for_log](const SceneLayer &layer,
										  uint32_t tex_w, uint32_t tex_h,
										  double elapsed_ms) {
			auto shared = weak_shared_for_log.lock();
			if (shared && shared->verbose_logging.load(std::memory_order_relaxed)) {
				blog(LOG_INFO, "[NaxTV][GC][Verbose] Re-rasterized layer '%s' (%s, %ux%u px, %.2f ms)",
				     layer.name.c_str(), layer_type_label(layer.type), tex_w, tex_h, elapsed_ms);
			}
		});
		context->shared->engine->set_template_prepare_hook(
			[](const LoadedTemplate &tpl) -> std::shared_ptr<void> { return SvgRasterizer::prepare(tpl); });
		context->shared->engine->set_template_applied_hook([raw_ctx](std::shared_ptr<const LoadedTemplate> tpl,
									     std::shared_ptr<void> prepared,
									     Scene &scene) {
			if (tpl) {
				auto prepared_svg = std::static_pointer_cast<PreparedSvgData>(prepared);
				raw_ctx->renderer.set_template(std::move(tpl), scene, std::move(prepared_svg));
			} else {
				raw_ctx->renderer.clear();
			}
		});
		context->shared->engine->subscribe(context->event_sink.get());

		const char *path = settings ? obs_data_get_string(settings, "template_path") : "";
		context->shared->registry_record =
			SourceRegistry::instance().register_source(source, context->shared->engine, path ? path : "");

		if (context->shared->registry_record) {
			std::weak_ptr<SourceSharedState> weak_shared = context->shared;
			const uint64_t instance_id = context->shared->registry_record->instance_id;
			context->shared->registry_record->set_load_template_handler(
				[weak_shared, instance_id](const std::filesystem::path &dir) -> Result<void> {
					auto shared = weak_shared.lock();
					if (!shared || !shared->engine) {
						return Result<void>::err(
							Error{"NXG-R010", "NaxTV GC source is no longer available"});
					}

					const std::string path_str = dir.u8string();
					PersistedControlsByTemplate persisted_copy;
					bool need_task = false;
					{
						std::lock_guard<std::mutex> lock(shared->mutex);
						if (shared->destroyed) {
							return Result<void>::err(Error{
								"NXG-R010", "NaxTV GC source is no longer available"});
						}
						shared->last_evaluated_path = path_str;
						shared->status_text = "Loading template...";
						shared->status_info_type = OBS_TEXT_INFO_NORMAL;
						persisted_copy = shared->persisted_controls;
						shared->pending_template_path_sync = path_str;
						const bool prev_path = shared->template_path_sync_scheduled.exchange(
							true, std::memory_order_acq_rel);
						const bool prev_status = shared->status_sync_scheduled.exchange(
							true, std::memory_order_acq_rel);
						need_task = !prev_path || !prev_status;
					}

					SourceRegistry::instance().update_template_path(instance_id, path_str);
					auto res = shared->engine->load_template(dir, std::move(persisted_copy), false);
					if (need_task) {
						auto *task = new UiSyncTask{shared, nullptr, false, false,
									    true,   false,   true};
						obs_queue_task(OBS_TASK_UI, &run_ui_sync_task, task, false);
					}
					return res;
				});
		}

		if (signal_handler_t *sh = obs_source_get_signal_handler(source)) {
			signal_handler_connect(sh, "rename", &on_source_renamed, raw_ctx);
		}

		gc_source_update(raw_ctx, settings);

		blog(LOG_INFO, "[NaxTV][GC] Source created successfully");
		return context.release();
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in source create: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in source create");
	}
	return nullptr;
}

static void gc_source_destroy(void *data)
{
	try {
		auto *context = static_cast<GcSource *>(data);
		if (!context) {
			return;
		}

		if (context->source) {
			if (signal_handler_t *sh = obs_source_get_signal_handler(context->source)) {
				signal_handler_disconnect(sh, "rename", &on_source_renamed, context);
			}
		}

		if (context->shared) {
			{
				std::lock_guard<std::mutex> lock(context->shared->mutex);
				context->shared->destroyed = true;
			}
			if (context->shared->registry_record) {
				context->shared->registry_record->set_load_template_handler(nullptr);
				SourceRegistry::instance().unregister_source(
					context->shared->registry_record->instance_id);
				context->shared->registry_record.reset();
			}
			if (context->shared->engine) {
				context->shared->engine->set_template_prepare_hook(nullptr);
				context->shared->engine->set_template_applied_hook(nullptr);
				context->shared->engine->unsubscribe(context->event_sink.get());
				context->shared->engine.reset();
			}
			context->shared->hotkeys.clear();
		}

		context->renderer.set_reraster_log_callback(nullptr);
		context->renderer.clear();
		blog(LOG_INFO, "[NaxTV][GC] Source destroyed");
		delete context;
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in source destroy: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in source destroy");
	}
}

static uint32_t gc_source_get_width(void *data)
{
	auto *context = static_cast<GcSource *>(data);
	return context ? context->width.load(std::memory_order_relaxed) : kDefaultWidth;
}

static uint32_t gc_source_get_height(void *data)
{
	auto *context = static_cast<GcSource *>(data);
	return context ? context->height.load(std::memory_order_relaxed) : kDefaultHeight;
}

static void gc_source_show(void *data)
{
	try {
		auto *context = static_cast<GcSource *>(data);
		if (!context || !context->shared || !context->shared->engine) {
			return;
		}

		if (context->reset_on_show.load(std::memory_order_relaxed)) {
			context->shared->engine->request_reset_on_show();
			blog(LOG_INFO, "[NaxTV][GC] Source shown (reset_on_show requested)");
		}
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in source show: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in source show");
	}
}

static void gc_source_hide(void *data)
{
	UNUSED_PARAMETER(data);
}

static void gc_source_video_tick(void *data, float seconds)
{
	try {
		auto *context = static_cast<GcSource *>(data);
		if (!context || !context->shared || !context->shared->engine) {
			return;
		}

		const bool measure_perf = context->debug_overlay.load(std::memory_order_relaxed);
		if (measure_perf) {
			const auto t0 = std::chrono::steady_clock::now();
			context->shared->engine->tick(seconds);
			const auto t1 = std::chrono::steady_clock::now();
			const double tick_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
			context->perf_.record_tick(seconds, tick_ms);
		} else {
			context->shared->engine->tick(seconds);
		}
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in video_tick: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in video_tick");
	}
}

static void gc_source_video_render(void *data, gs_effect_t *effect)
{
	UNUSED_PARAMETER(effect);
	try {
		auto *context = static_cast<GcSource *>(data);
		if (!context || !context->shared || !context->shared->engine) {
			return;
		}

		const uint32_t out_w = context->width.load(std::memory_order_relaxed);
		const uint32_t out_h = context->height.load(std::memory_order_relaxed);
		const bool show_debug = context->debug_overlay.load(std::memory_order_relaxed);
		const bool verbose = context->shared->verbose_logging.load(std::memory_order_relaxed);

		if (show_debug) {
			const auto t0 = std::chrono::steady_clock::now();
			context->renderer.render(context->shared->engine->scene(), out_w, out_h, verbose);
			const auto t1 = std::chrono::steady_clock::now();
			const double render_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

			context->perf_.record_render(render_ms, context->renderer.last_frame_reraster_count());
			context->shared->engine->animator().collect_active_clips_debug(context->active_clips_scratch_);

			DebugFrameMetrics metrics;
			context->perf_.fill_metrics(metrics);
			metrics.texture_count = context->renderer.active_texture_count();
			metrics.canvas_width = context->shared->engine->scene().canvas().width;
			metrics.canvas_height = context->shared->engine->scene().canvas().height;
			metrics.output_width = out_w;
			metrics.output_height = out_h;
			const auto tpl = context->shared->engine->active_template();
			if (tpl) {
				metrics.template_id = tpl->manifest.meta.id;
			}
			metrics.active_clips = &context->active_clips_scratch_;

			context->renderer.render_debug_overlay(context->shared->engine->scene(), metrics, out_w, out_h);
			context->debug_overlay_was_active_ = true;
		} else {
			if (context->debug_overlay_was_active_) {
				context->renderer.release_debug_overlay_in_graphics();
				context->perf_.reset();
				context->debug_overlay_was_active_ = false;
			}
			context->renderer.render(context->shared->engine->scene(), out_w, out_h, verbose);
		}
	} catch (const std::exception &ex) {
		blog(LOG_ERROR, "[NaxTV][GC] Exception in video_render: %s", ex.what());
	} catch (...) {
		blog(LOG_ERROR, "[NaxTV][GC] Unknown exception in video_render");
	}
}

static struct obs_source_info init_source_info()
{
	struct obs_source_info info = {};
	info.id = "naxtv_gc_source";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_DO_NOT_DUPLICATE | OBS_SOURCE_SRGB;
	info.get_name = gc_source_get_name;
	info.create = gc_source_create;
	info.destroy = gc_source_destroy;
	info.get_width = gc_source_get_width;
	info.get_height = gc_source_get_height;
	info.get_defaults = gc_source_get_defaults;
	info.get_properties = gc_source_get_properties;
	info.update = gc_source_update;
	info.save = gc_source_save;
	info.show = gc_source_show;
	info.hide = gc_source_hide;
	info.video_tick = gc_source_video_tick;
	info.video_render = gc_source_video_render;
	info.icon_type = OBS_ICON_TYPE_CUSTOM;
	return info;
}

struct obs_source_info gc_source_info = init_source_info();

} // namespace naxtv::gc

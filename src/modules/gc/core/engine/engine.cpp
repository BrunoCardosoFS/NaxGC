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

#include "modules/gc/core/engine/engine.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <exception>
#include <thread>
#include <utility>

#include "modules/gc/core/engine/control_persistence.hpp"
#include "common/util/color.hpp"
#include "modules/gc/core/util/property_path.hpp"

namespace naxtv::gc {

namespace {

Result<PropertyValue> coerce_property_for_manifest(const Manifest &manifest, std::string_view path, PropertyValue value)
{
	std::string_view layer_name;
	std::string_view prop_name;
	if (!split_layer_prop_path(path, layer_name, prop_name)) {
		return Result<PropertyValue>::err(
			Error{"NXG-R001", "invalid property path '" + std::string(path) + "'"});
	}

	auto l_it = manifest.layers.find(std::string(layer_name));
	if (l_it == manifest.layers.end()) {
		return Result<PropertyValue>::err(
			Error{"NXG-R001", "layer '" + std::string(layer_name) + "' does not exist"});
	}

	auto expected = get_layer_property_kind(l_it->second.type, prop_name);
	if (!expected.has_value()) {
		return Result<PropertyValue>::err(Error{"NXG-R001", "property '" + std::string(prop_name) +
									    "' does not exist on layer '" +
									    std::string(layer_name) + "'"});
	}

	switch (*expected) {
	case PropertyValueKind::Bool:
		if (!std::holds_alternative<bool>(value)) {
			return Result<PropertyValue>::err(Error{"NXG-R002", "expected boolean value"});
		}
		break;
	case PropertyValueKind::Number:
		if (const auto *d = std::get_if<double>(&value)) {
			if (!std::isfinite(*d)) {
				return Result<PropertyValue>::err(Error{"NXG-R002", "expected finite number value"});
			}
			if (prop_name == "strokeWidth" && *d < 0.0) {
				return Result<PropertyValue>::err(
					Error{"NXG-R002", "strokeWidth must be non-negative"});
			}
			if (prop_name == "size" && *d <= 0.0) {
				return Result<PropertyValue>::err(Error{"NXG-R002", "text size must be > 0"});
			}
		} else {
			return Result<PropertyValue>::err(Error{"NXG-R002", "expected finite number value"});
		}
		break;
	case PropertyValueKind::String:
		if (!std::holds_alternative<std::string>(value)) {
			return Result<PropertyValue>::err(Error{"NXG-R002", "expected string value"});
		}
		break;
	case PropertyValueKind::Color:
		if (std::holds_alternative<Color>(value)) {
			break;
		}
		if (const auto *s = std::get_if<std::string>(&value)) {
			auto parsed = parse_color(*s);
			if (parsed.is_ok()) {
				value = parsed.value();
				break;
			}
		}
		return Result<PropertyValue>::err(Error{"NXG-R002", "expected color value (#RRGGBB or #RRGGBBAA)"});
	}

	return Result<PropertyValue>::ok(std::move(value));
}

std::size_t write_digits(char *dst, std::size_t cap, std::size_t pos, int value, int width) noexcept
{
	if (pos + static_cast<std::size_t>(width) > cap) {
		return pos;
	}
	int v = (value < 0) ? 0 : value;
	for (int i = width - 1; i >= 0; --i) {
		dst[pos + static_cast<std::size_t>(i)] = static_cast<char>('0' + (v % 10));
		v /= 10;
	}
	return pos + static_cast<std::size_t>(width);
}

std::size_t format_clock_time(std::string_view fmt, const std::tm &tm_val, char *out, std::size_t out_cap) noexcept
{
	std::size_t pos = 0;
	std::size_t i = 0;
	while (i < fmt.size() && pos < out_cap) {
		const std::string_view rem = fmt.substr(i);
		if (rem.rfind("YYYY", 0) == 0) {
			pos = write_digits(out, out_cap, pos, tm_val.tm_year + 1900, 4);
			i += 4;
		} else if (rem.rfind("MM", 0) == 0) {
			pos = write_digits(out, out_cap, pos, tm_val.tm_mon + 1, 2);
			i += 2;
		} else if (rem.rfind("DD", 0) == 0) {
			pos = write_digits(out, out_cap, pos, tm_val.tm_mday, 2);
			i += 2;
		} else if (rem.rfind("HH", 0) == 0) {
			pos = write_digits(out, out_cap, pos, tm_val.tm_hour, 2);
			i += 2;
		} else if (rem.rfind("hh", 0) == 0) {
			int h12 = tm_val.tm_hour % 12;
			if (h12 == 0) {
				h12 = 12;
			}
			pos = write_digits(out, out_cap, pos, h12, 2);
			i += 2;
		} else if (rem.rfind("mm", 0) == 0) {
			pos = write_digits(out, out_cap, pos, tm_val.tm_min, 2);
			i += 2;
		} else if (rem.rfind("ss", 0) == 0) {
			pos = write_digits(out, out_cap, pos, tm_val.tm_sec, 2);
			i += 2;
		} else if (rem[0] == 'A' || rem[0] == 'a') {
			const bool pm = (tm_val.tm_hour >= 12);
			const char *ampm = (rem[0] == 'A') ? (pm ? "PM" : "AM") : (pm ? "pm" : "am");
			if (pos + 2 <= out_cap) {
				out[pos++] = ampm[0];
				out[pos++] = ampm[1];
			}
			i += 1;
		} else {
			out[pos++] = rem[0];
			i += 1;
		}
	}
	return pos;
}

std::string apply_control_to_scene(Scene &scene, const ControlDef &ctrl, const PropertyValue &val)
{
	std::string primary_path;
	if (!ctrl.buffered) {
		if (ctrl.type == ControlType::Dropdown) {
			bool applied_state = false;
			if (const auto *state_str = std::get_if<std::string>(&val)) {
				for (const auto &opt : ctrl.options) {
					if (opt.apply.has_value() && *opt.apply == *state_str) {
						scene.apply_state(*opt.apply);
						applied_state = true;
						break;
					}
				}
			}
			if (!applied_state) {
				for (const std::string &bind : ctrl.binds) {
					scene.set_property_base(bind, val);
					if (primary_path.empty()) {
						primary_path = bind;
					}
				}
			}
		} else {
			for (const std::string &bind : ctrl.binds) {
				scene.set_property_base(bind, val);
				if (primary_path.empty()) {
					primary_path = bind;
				}
			}
		}
	}

	scene.set_control_value(ctrl.key, val);
	return primary_path;
}

std::optional<PropertyValue> resolve_control_default_value(const ControlDef &ctrl, const Manifest &manifest)
{
	if (ctrl.default_value.has_value()) {
		PropertyValue val = *ctrl.default_value;
		if (coerce_control_value(ctrl, manifest, val)) {
			return val;
		}
	}

	if (ctrl.type == ControlType::Dropdown && !ctrl.options.empty()) {
		const auto &first = ctrl.options.front();
		if (first.apply.has_value()) {
			return PropertyValue{*first.apply};
		}
		if (first.value.has_value()) {
			PropertyValue val = *first.value;
			if (coerce_control_value(ctrl, manifest, val)) {
				return val;
			}
		}
	}

	if (!ctrl.binds.empty()) {
		std::string_view layer_name;
		std::string_view prop_name;
		if (split_layer_prop_path(ctrl.binds.front(), layer_name, prop_name)) {
			auto it = manifest.layers.find(std::string(layer_name));
			if (it != manifest.layers.end()) {
				const LayerDef &ldef = it->second;
				std::optional<PropertyValue> candidate;
				if (prop_name == "x" || prop_name == "y" || prop_name == "rotation") {
					candidate = 0.0;
				} else if (prop_name == "scale" || prop_name == "scaleX" || prop_name == "scaleY") {
					candidate = 1.0;
				} else if (prop_name == "opacity") {
					candidate = ldef.opacity;
				} else if (prop_name == "visible") {
					candidate = ldef.visible;
				} else if (prop_name == "fill") {
					candidate = ldef.fill.value_or(Color{0, 0, 0, 255});
				} else if (prop_name == "stroke") {
					candidate = ldef.stroke.value_or(Color{0, 0, 0, 255});
				} else if (prop_name == "strokeWidth") {
					candidate = ldef.stroke_width.value_or(0.0);
				} else if (prop_name == "text") {
					candidate = ldef.text;
				} else if (prop_name == "color") {
					candidate = ldef.color;
				} else if (prop_name == "size") {
					candidate = ldef.size;
				} else if (prop_name == "src") {
					candidate = ldef.src;
				}
				if (candidate.has_value() && coerce_control_value(ctrl, manifest, *candidate)) {
					return candidate;
				}
			}
		}
	}

	std::optional<PropertyValue> fallback;
	switch (ctrl.type) {
	case ControlType::Text:
		fallback = std::string{};
		break;
	case ControlType::Number: {
		const double min_v = ctrl.min.value_or(-1e9);
		const double max_v = ctrl.max.value_or(1e9);
		fallback = std::clamp(0.0, min_v, max_v);
		break;
	}
	case ControlType::Toggle:
		fallback = false;
		break;
	case ControlType::Color:
		fallback = Color{255, 255, 255, 255};
		break;
	case ControlType::Dropdown:
	case ControlType::Button:
	case ControlType::Label:
	case ControlType::Separator:
		return std::nullopt;
	}

	if (fallback.has_value() && coerce_control_value(ctrl, manifest, *fallback)) {
		return fallback;
	}
	return std::nullopt;
}

} // namespace

class SharedTemplateLoader {
public:
	static std::shared_ptr<SharedTemplateLoader> acquire()
	{
		std::lock_guard<std::mutex> lock(g_instance_mutex_);
		auto inst = g_instance_.lock();
		if (!inst) {
			inst = std::make_shared<SharedTemplateLoader>();
			g_instance_ = inst;
		}
		return inst;
	}

	SharedTemplateLoader() { worker_thread_ = std::thread(&SharedTemplateLoader::worker_loop, this); }

	~SharedTemplateLoader()
	{
		{
			std::lock_guard<std::mutex> lock(queue_mutex_);
			stop_ = true;
			jobs_.clear();
		}
		cv_.notify_all();
		if (worker_thread_.joinable()) {
			worker_thread_.join();
		}
	}

	void enqueue(Engine *engine)
	{
		if (!engine) {
			return;
		}
		{
			std::lock_guard<std::mutex> lock(queue_mutex_);
			if (stop_) {
				return;
			}
			if (std::find(jobs_.begin(), jobs_.end(), engine) == jobs_.end()) {
				jobs_.push_back(engine);
			}
		}
		cv_.notify_one();
	}

	void detach_engine(Engine *engine)
	{
		std::unique_lock<std::mutex> lock(queue_mutex_);
		jobs_.erase(std::remove(jobs_.begin(), jobs_.end(), engine), jobs_.end());
		detach_cv_.wait(lock, [this, engine]() { return active_engine_ != engine; });
	}

private:
	void worker_loop()
	{
		for (;;) {
			Engine *engine = nullptr;
			{
				std::unique_lock<std::mutex> lock(queue_mutex_);
				cv_.wait(lock, [this]() { return stop_ || !jobs_.empty(); });
				if (stop_) {
					return;
				}
				engine = jobs_.front();
				jobs_.pop_front();
				active_engine_ = engine;
			}

			std::optional<Engine::LoadRequest> req;
			{
				std::lock_guard<std::mutex> llock(engine->load_mutex_);
				if (!engine->cancelled_ && engine->pending_request_.has_value()) {
					req = std::move(*engine->pending_request_);
					engine->pending_request_.reset();
					engine->active_worker_request_id_ = req->request_id;
				}
			}

			if (req.has_value()) {
				engine->process_load_request(std::move(*req));
			}

			{
				std::lock_guard<std::mutex> lock(queue_mutex_);
				active_engine_ = nullptr;
			}
			detach_cv_.notify_all();
		}
	}

	static inline std::mutex g_instance_mutex_;
	static inline std::weak_ptr<SharedTemplateLoader> g_instance_;

	std::mutex queue_mutex_;
	std::condition_variable cv_;
	std::condition_variable detach_cv_;
	std::deque<Engine *> jobs_;
	Engine *active_engine_{nullptr};
	bool stop_{false};
	std::thread worker_thread_;
};

Engine::Engine(std::size_t queue_capacity)
	: published_snapshot_(std::make_shared<const Snapshot>()),
	  queue_(queue_capacity),
	  shared_loader_(SharedTemplateLoader::acquire())
{
	drained_commands_.reserve(64);
	pending_events_.reserve(16);
	dispatch_events_scratch_.reserve(16);
	sinks_copy_scratch_.reserve(8);

	AnimatorEventCallbacks callbacks;
	callbacks.on_clip_started = [this](std::string_view clip_name, std::optional<std::string_view> parent_name) {
		snapshot_dirty_ = true;
		ClipStartedEvent ev;
		ev.clip = std::string(clip_name);
		if (parent_name.has_value()) {
			ev.parent = std::string(*parent_name);
		}
		emit_event(std::move(ev));
	};
	callbacks.on_clip_finished = [this](std::string_view clip_name, bool stopped) {
		snapshot_dirty_ = true;
		ClipFinishedEvent ev;
		ev.clip = std::string(clip_name);
		ev.reason = stopped ? ClipFinishReason::Stopped : ClipFinishReason::End;
		emit_event(std::move(ev));
	};
	callbacks.on_state_applied = [this](std::string_view state_name) {
		sync_controls_for_state(state_name, current_state_origin_);
	};
	callbacks.on_commit_controls = [this](const ActionStepDef &step) {
		commit_controls_in_tick(step);
	};
	animator_.set_event_callbacks(std::move(callbacks));
}

Engine::~Engine()
{
	{
		std::lock_guard<std::mutex> lock(load_mutex_);
		cancelled_ = true;
		pending_request_.reset();
	}
	idle_cv_.notify_all();
	if (shared_loader_) {
		shared_loader_->detach_engine(this);
		shared_loader_.reset();
	}
}

void Engine::mark_load_finished(uint64_t req_id)
{
	std::lock_guard<std::mutex> lock(load_mutex_);
	if (active_worker_request_id_ == req_id) {
		active_worker_request_id_ = 0;
	}
	if (!pending_request_.has_value() && active_worker_request_id_ == 0) {
		idle_cv_.notify_all();
	}
}

void Engine::process_load_request(LoadRequest req)
{
	try {
		TemplateLoadResult res = load_template_package(req.dir);

		std::shared_ptr<void> prepared;
		if (res.is_ok() && res.loaded.has_value()) {
			TemplatePrepareHook prep_hook;
			{
				std::lock_guard<std::mutex> hlock(prepare_hook_mutex_);
				prep_hook = template_prepare_hook_;
			}
			if (prep_hook) {
				prepared = prep_hook(*res.loaded);
			}
		}

		// Check if a newer load request already superseded this one before pushing
		bool superseded = false;
		{
			std::lock_guard<std::mutex> lock(load_mutex_);
			if (cancelled_ || pending_request_.has_value() ||
			    req.request_id < next_request_id_.load(std::memory_order_acquire)) {
				superseded = true;
			}
		}

		if (!superseded) {
			if (res.is_ok() && res.loaded.has_value()) {
				CmdApplyLoadedTemplate cmd;
				cmd.tpl = std::make_shared<const LoadedTemplate>(std::move(*res.loaded));
				cmd.prepared_assets = std::move(prepared);
				cmd.directory = req.dir;
				cmd.warnings = res.warnings();
				cmd.persisted_by_template = std::move(req.persisted);
				cmd.preserve_current_controls = req.preserve_current_controls;
				cmd.request_id = req.request_id;
				queue_.push(std::move(cmd), true);
			} else {
				CmdReportTemplateError cmd;
				cmd.errors = res.errors();
				if (cmd.errors.empty()) {
					cmd.errors.push_back(Diagnostic{DiagnosticSeverity::Error, "NXG-E003", "",
									"failed to load template"});
				}
				cmd.request_id = req.request_id;
				queue_.push(std::move(cmd), true);
			}
		}
	} catch (const std::exception &ex) {
		CmdReportTemplateError cmd;
		cmd.errors.push_back(Diagnostic{DiagnosticSeverity::Error, "NXG-E003", "",
						std::string("unexpected error loading template: ") + ex.what()});
		cmd.request_id = req.request_id;
		queue_.push(std::move(cmd), true);
	} catch (...) {
		CmdReportTemplateError cmd;
		cmd.errors.push_back(Diagnostic{DiagnosticSeverity::Error, "NXG-E003", "",
						"unexpected unknown error loading template"});
		cmd.request_id = req.request_id;
		queue_.push(std::move(cmd), true);
	}

	mark_load_finished(req.request_id);
}

Result<void> Engine::load_template(const std::filesystem::path &dir, PersistedControlsByTemplate persisted,
				   bool preserve_current_controls)
{
	if (dir.empty()) {
		clear_template();
		return Result<void>::ok();
	}

	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		last_requested_directory_ = dir;
	}

	const uint64_t req_id = next_request_id_.fetch_add(1, std::memory_order_acq_rel) + 1;
	{
		std::lock_guard<std::mutex> lock(load_mutex_);
		pending_request_ = LoadRequest{req_id, dir, std::move(persisted), preserve_current_controls};
	}
	if (shared_loader_) {
		shared_loader_->enqueue(this);
	}
	return Result<void>::ok();
}

Result<void> Engine::reload_template()
{
	std::filesystem::path dir;
	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		dir = last_requested_directory_;
	}
	if (dir.empty()) {
		return Result<void>::err(Error{"NXG-R004", "no template directory configured"});
	}
	return load_template(dir, {}, true);
}

void Engine::clear_template()
{
	{
		std::lock_guard<std::mutex> lock(state_mutex_);
		last_requested_directory_.clear();
	}
	const uint64_t req_id = next_request_id_.fetch_add(1, std::memory_order_acq_rel) + 1;
	{
		std::lock_guard<std::mutex> lock(load_mutex_);
		pending_request_.reset();
	}
	queue_.push(CmdClearTemplate{req_id}, true);
}

void Engine::wait_for_pending_loads()
{
	std::unique_lock<std::mutex> lock(load_mutex_);
	idle_cv_.wait(lock, [this]() {
		return cancelled_ || (active_worker_request_id_ == 0 && !pending_request_.has_value());
	});
}

bool Engine::is_loading_template() const noexcept
{
	std::lock_guard<std::mutex> lock(load_mutex_);
	return active_worker_request_id_ != 0 || pending_request_.has_value();
}

TemplateInfo Engine::template_info() const
{
	std::lock_guard<std::mutex> lock(state_mutex_);
	TemplateInfo info;
	if (published_template_) {
		info.loaded = true;
		info.id = published_template_->manifest.meta.id;
		info.name = published_template_->manifest.meta.name;
		info.version = published_template_->manifest.meta.version;
		info.directory = last_requested_directory_;
	}
	return info;
}

std::shared_ptr<const LoadedTemplate> Engine::active_template() const
{
	std::lock_guard<std::mutex> lock(state_mutex_);
	return published_template_;
}

std::shared_ptr<const Snapshot> Engine::snapshot() const
{
	std::lock_guard<std::mutex> lock(state_mutex_);
	return published_snapshot_;
}

void Engine::subscribe(EventSink *sink)
{
	if (!sink) {
		return;
	}
	std::lock_guard<std::mutex> lock(sinks_mutex_);
	if (std::find(sinks_.begin(), sinks_.end(), sink) == sinks_.end()) {
		sinks_.push_back(sink);
	}
}

void Engine::unsubscribe(EventSink *sink)
{
	if (!sink) {
		return;
	}
	std::lock_guard<std::mutex> lock(sinks_mutex_);
	sinks_.erase(std::remove(sinks_.begin(), sinks_.end(), sink), sinks_.end());
}

void Engine::set_template_prepare_hook(TemplatePrepareHook hook)
{
	std::lock_guard<std::mutex> lock(prepare_hook_mutex_);
	template_prepare_hook_ = std::move(hook);
}

void Engine::set_template_applied_hook(TemplateAppliedHook hook)
{
	template_applied_hook_ = std::move(hook);
}

void Engine::set_clock_provider(ClockProvider provider)
{
	std::lock_guard<std::mutex> lock(clock_mutex_);
	clock_provider_ = std::move(provider);
	has_custom_clock_.store(static_cast<bool>(clock_provider_), std::memory_order_release);
	clock_provider_gen_.fetch_add(1, std::memory_order_release);
}

Result<PropertyValue> Engine::validate_control_value(const Manifest &manifest, std::string_view key,
						     PropertyValue value) const
{
	const ControlDef *ctrl = find_control_def(manifest, key);
	if (!ctrl) {
		return Result<PropertyValue>::err(
			Error{"NXG-R001", "control '" + std::string(key) + "' does not exist"});
	}
	if (!coerce_control_value(*ctrl, manifest, value)) {
		return Result<PropertyValue>::err(
			Error{"NXG-R002", "value is incompatible with control '" + std::string(key) + "'"});
	}
	return Result<PropertyValue>::ok(std::move(value));
}

Result<PropertyValue> Engine::validate_property_value(const Manifest &manifest, std::string_view path,
						      PropertyValue value) const
{
	return coerce_property_for_manifest(manifest, path, std::move(value));
}

Result<void> Engine::set_control(std::string_view key, PropertyValue value, ChangeOrigin origin)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}

	auto validated = validate_control_value(tpl->manifest, key, std::move(value));
	if (validated.is_err()) {
		return Result<void>::err(validated.error());
	}

	return queue_.push(CmdSetControl{std::string(key), std::move(validated.value()), origin});
}

Result<void> Engine::toggle_control(std::string_view key, ChangeOrigin origin)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}
	const ControlDef *ctrl = find_control_def(tpl->manifest, key);
	if (!ctrl) {
		return Result<void>::err(Error{"NXG-R001", "control '" + std::string(key) + "' does not exist"});
	}
	if (ctrl->type != ControlType::Toggle) {
		return Result<void>::err(Error{"NXG-R002", "control '" + std::string(key) + "' is not a toggle"});
	}
	return queue_.push(CmdToggleControl{std::string(key), origin});
}

Result<void> Engine::set_property(std::string_view path, PropertyValue value, ChangeOrigin origin)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}

	auto validated = validate_property_value(tpl->manifest, path, std::move(value));
	if (validated.is_err()) {
		return Result<void>::err(validated.error());
	}

	return queue_.push(CmdSetProperty{std::string(path), std::move(validated.value()), origin});
}

Result<void> Engine::set_many(const std::vector<ControlKeyValue> &items, ChangeOrigin origin)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}

	std::vector<ControlKeyValue> validated_items;
	validated_items.reserve(items.size());

	for (const auto &item : items) {
		if (item.is_property_path) {
			auto res = validate_property_value(tpl->manifest, item.key_or_path, item.value);
			if (res.is_err()) {
				return Result<void>::err(res.error());
			}
			validated_items.push_back(ControlKeyValue{item.key_or_path, true, std::move(res.value())});
		} else {
			auto res = validate_control_value(tpl->manifest, item.key_or_path, item.value);
			if (res.is_err()) {
				return Result<void>::err(res.error());
			}
			validated_items.push_back(ControlKeyValue{item.key_or_path, false, std::move(res.value())});
		}
	}

	return queue_.push(CmdSetMany{std::move(validated_items), origin});
}

Result<void> Engine::take(const std::vector<ControlKeyValue> &items, std::string_view action_name, ChangeOrigin origin)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}

	std::vector<ControlKeyValue> validated_items;
	validated_items.reserve(items.size());

	for (const auto &item : items) {
		if (item.is_property_path) {
			auto res = validate_property_value(tpl->manifest, item.key_or_path, item.value);
			if (res.is_err()) {
				return Result<void>::err(res.error());
			}
			validated_items.push_back(ControlKeyValue{item.key_or_path, true, std::move(res.value())});
		} else {
			auto res = validate_control_value(tpl->manifest, item.key_or_path, item.value);
			if (res.is_err()) {
				return Result<void>::err(res.error());
			}
			validated_items.push_back(ControlKeyValue{item.key_or_path, false, std::move(res.value())});
		}
	}

	if (tpl->manifest.actions.find(std::string(action_name)) == tpl->manifest.actions.end()) {
		return Result<void>::err(Error{"NXG-R003", "action '" + std::string(action_name) + "' does not exist"});
	}

	return queue_.push(CmdTake{std::move(validated_items), std::string(action_name), origin});
}

Result<void> Engine::apply_state(std::string_view state_name, ChangeOrigin origin)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}
	if (tpl->manifest.states.find(std::string(state_name)) == tpl->manifest.states.end()) {
		return Result<void>::err(Error{"NXG-R003", "state '" + std::string(state_name) + "' does not exist"});
	}
	return queue_.push(CmdApplyState{std::string(state_name), origin});
}

Result<void> Engine::reset_controls(ChangeOrigin origin)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}
	return queue_.push(CmdResetControls{origin});
}

Result<void> Engine::run_action(std::string_view action_name, ChangeOrigin origin)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}
	if (tpl->manifest.actions.find(std::string(action_name)) == tpl->manifest.actions.end()) {
		return Result<void>::err(Error{"NXG-R003", "action '" + std::string(action_name) + "' does not exist"});
	}
	return queue_.push(CmdRunAction{std::string(action_name), origin});
}

Result<void> Engine::play(std::string_view clip_name)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}
	if (tpl->manifest.animations.find(std::string(clip_name)) == tpl->manifest.animations.end()) {
		return Result<void>::err(Error{"NXG-R003", "clip '" + std::string(clip_name) + "' does not exist"});
	}
	return queue_.push(CmdPlay{std::string(clip_name)});
}

Result<void> Engine::stop(std::string_view clip_name)
{
	const auto tpl = active_template();
	if (!tpl) {
		return Result<void>::err(Error{"NXG-R004", "no active template loaded"});
	}
	if (tpl->manifest.animations.find(std::string(clip_name)) == tpl->manifest.animations.end()) {
		return Result<void>::err(Error{"NXG-R003", "clip '" + std::string(clip_name) + "' does not exist"});
	}
	return queue_.push(CmdStop{std::string(clip_name)});
}

void Engine::request_reset_on_show()
{
	queue_.push(CmdResetOnShow{}, true);
}

void Engine::emit_event(EngineEvent ev)
{
	pending_events_.push_back(std::move(ev));
}

void Engine::dispatch_pending_events()
{
	if (pending_events_.empty()) {
		return;
	}
	dispatch_events_scratch_.clear();
	dispatch_events_scratch_.swap(pending_events_);

	sinks_copy_scratch_.clear();
	{
		std::lock_guard<std::mutex> lock(sinks_mutex_);
		sinks_copy_scratch_ = sinks_;
	}

	for (const auto &ev : dispatch_events_scratch_) {
		for (EventSink *sink : sinks_copy_scratch_) {
			if (sink) {
				sink->on_engine_event(ev);
			}
		}
	}
}

void Engine::publish_snapshot_unlocked()
{
	auto snap = std::make_shared<Snapshot>();
	if (active_template_) {
		snap->template_id = active_template_->manifest.meta.id;
		snap->template_name = active_template_->manifest.meta.name;
		snap->controls = scene_.control_values();
		snap->active_clips = animator_.active_clip_names();
	}
	snap->tick_index = tick_index_;
	snap->template_generation = template_generation_;

	std::lock_guard<std::mutex> lock(state_mutex_);
	published_template_ = active_template_;
	published_snapshot_ = std::move(snap);
}

void Engine::clear_active_template_on_tick()
{
	animator_.reset();
	active_template_.reset();
	active_directory_.clear();
	scene_ = Scene{};
	last_clock_epoch_sec_ = -1;
	if (template_applied_hook_) {
		template_applied_hook_(nullptr, nullptr, scene_);
	}
	++template_generation_;
	snapshot_dirty_ = true;
}

void Engine::apply_control_in_tick(std::string_view key, PropertyValue val, ChangeOrigin origin, bool evaluate_now)
{
	if (!active_template_) {
		return;
	}
	const ControlDef *ctrl = find_control_def(active_template_->manifest, key);
	if (!ctrl) {
		return;
	}
	if (!coerce_control_value(*ctrl, active_template_->manifest, val)) {
		return;
	}

	bool prev_toggle_val = false;
	if (ctrl->type == ControlType::Toggle) {
		if (const PropertyValue *prev_pv = scene_.find_control_value(key)) {
			if (const auto *b = std::get_if<bool>(prev_pv)) {
				prev_toggle_val = *b;
			}
		} else if (ctrl->default_value.has_value()) {
			if (const auto *b = std::get_if<bool>(&*ctrl->default_value)) {
				prev_toggle_val = *b;
			}
		}
	}

	std::optional<std::string> applied_state_name;
	if (!ctrl->buffered && ctrl->type == ControlType::Dropdown) {
		if (const auto *state_str = std::get_if<std::string>(&val)) {
			for (const auto &opt : ctrl->options) {
				if (opt.apply.has_value() && *opt.apply == *state_str) {
					applied_state_name = *opt.apply;
					break;
				}
			}
		}
	}

	std::string primary_path = apply_control_to_scene(scene_, *ctrl, val);
	if (primary_path.empty() && applied_state_name.has_value()) {
		primary_path = "state:" + *applied_state_name;
	}
	if (evaluate_now) {
		scene_.evaluate_transforms();
	}

	snapshot_dirty_ = true;
	emit_event(StateChangedEvent{std::string(key), std::move(primary_path), val, origin});

	if (applied_state_name.has_value()) {
		sync_controls_for_state(*applied_state_name, origin, key);
	}

	if (ctrl->type == ControlType::Toggle) {
		if (const auto *new_b = std::get_if<bool>(&val)) {
			if (*new_b != prev_toggle_val) {
				const std::optional<std::string> &act = *new_b ? ctrl->on_action : ctrl->off_action;
				if (act.has_value()) {
					const ChangeOrigin saved_origin = current_state_origin_;
					current_state_origin_ = ChangeOrigin::Action;
					animator_.run_action(*act);
					current_state_origin_ = saved_origin;
				}
			}
		}
	}
}

void Engine::commit_controls_in_tick(const ActionStepDef &step)
{
	if (!active_template_ || !active_template_->manifest.panel.has_value()) {
		return;
	}

	for (const auto &sec : active_template_->manifest.panel->sections) {
		for (const auto &ctrl : sec.controls) {
			if (ctrl.key.empty() || ctrl.binds.empty()) {
				continue;
			}
			const bool targeted = step.commit_all
						      ? ctrl.buffered
						      : (std::find(step.commit_keys.begin(), step.commit_keys.end(),
								   ctrl.key) != step.commit_keys.end());
			if (!targeted) {
				continue;
			}
			const PropertyValue *staged = scene_.find_control_value(ctrl.key);
			if (!staged) {
				continue;
			}
			for (const std::string &bind : ctrl.binds) {
				scene_.set_property_base(bind, *staged);
			}
		}
	}

	scene_.evaluate_transforms();
	snapshot_dirty_ = true;
}

void Engine::update_clock_layers_in_tick()
{
	const uint64_t gen = clock_provider_gen_.load(std::memory_order_acquire);
	std::time_t now = 0;
	if (has_custom_clock_.load(std::memory_order_acquire)) {
		std::lock_guard<std::mutex> lock(clock_mutex_);
		now = clock_provider_ ? clock_provider_() : std::time(nullptr);
	} else {
		now = std::time(nullptr);
	}

	if (now == last_clock_epoch_sec_ && gen == last_clock_provider_gen_) {
		return;
	}
	last_clock_epoch_sec_ = now;
	last_clock_provider_gen_ = gen;

	std::tm tm_val{};
#ifdef _WIN32
	if (localtime_s(&tm_val, &now) != 0) {
		return;
	}
#else
	if (localtime_r(&now, &tm_val) == nullptr) {
		return;
	}
#endif

	char buf[kMaxClockFormatLength * 2];
	for (std::size_t i = 0; i < scene_.layers().size(); ++i) {
		const SceneLayer &layer = scene_.layers()[i];
		if (layer.clock_format.empty()) {
			continue;
		}
		const std::size_t len = format_clock_time(layer.clock_format, tm_val, buf, sizeof(buf));
		scene_.set_layer_clock_text_if_changed(i, std::string_view(buf, len));
	}
}

void Engine::apply_property_in_tick(std::string_view path, PropertyValue val, ChangeOrigin origin, bool evaluate_now)
{
	if (!active_template_) {
		return;
	}
	auto coerced = coerce_property_for_manifest(active_template_->manifest, path, std::move(val));
	if (coerced.is_err()) {
		return;
	}
	if (scene_.set_property_base(path, coerced.value()).is_err()) {
		return;
	}
	if (evaluate_now) {
		scene_.evaluate_transforms();
	}
	sync_controls_for_property(path, coerced.value(), origin);
}

void Engine::sync_controls_for_property(std::string_view path, const PropertyValue &val, ChangeOrigin origin)
{
	if (!active_template_) {
		return;
	}
	const Manifest &manifest = active_template_->manifest;
	bool matched_any = false;
	if (manifest.panel.has_value()) {
		for (const auto &sec : manifest.panel->sections) {
			for (const auto &ctrl : sec.controls) {
				if (ctrl.key.empty() || ctrl.buffered) {
					continue;
				}
				const bool bound = std::find(ctrl.binds.begin(), ctrl.binds.end(), path) !=
						   ctrl.binds.end();
				if (!bound) {
					continue;
				}
				PropertyValue candidate = val;
				if (!coerce_control_value(ctrl, manifest, candidate)) {
					continue;
				}
				scene_.set_control_value(ctrl.key, candidate);
				snapshot_dirty_ = true;
				emit_event(
					StateChangedEvent{ctrl.key, std::string(path), std::move(candidate), origin});
				matched_any = true;
			}
		}
	}
	if (!matched_any) {
		emit_event(StateChangedEvent{"", std::string(path), val, origin});
	}
}

void Engine::sync_controls_for_state(std::string_view state_name, ChangeOrigin origin,
				     std::string_view skip_control_key)
{
	if (!active_template_) {
		return;
	}
	const Manifest &manifest = active_template_->manifest;
	auto state_it = manifest.states.find(std::string(state_name));
	if (state_it == manifest.states.end()) {
		return;
	}

	bool dropdown_matched = false;
	if (manifest.panel.has_value()) {
		for (const auto &sec : manifest.panel->sections) {
			for (const auto &ctrl : sec.controls) {
				if (ctrl.key.empty() || ctrl.key == skip_control_key) {
					continue;
				}
				if (ctrl.type == ControlType::Dropdown) {
					bool matches_state = false;
					for (const auto &opt : ctrl.options) {
						if (opt.apply.has_value() && *opt.apply == state_name) {
							matches_state = true;
							break;
						}
					}
					if (matches_state) {
						PropertyValue sval{std::string(state_name)};
						scene_.set_control_value(ctrl.key, sval);
						snapshot_dirty_ = true;
						emit_event(StateChangedEvent{ctrl.key,
									     "state:" + std::string(state_name),
									     std::move(sval), origin});
						dropdown_matched = true;
					}
				} else if (!ctrl.binds.empty()) {
					for (const std::string &bind : ctrl.binds) {
						auto prop_it = std::find_if(state_it->second.entries.begin(),
									    state_it->second.entries.end(),
									    [&bind](const StateEntryDef &e) {
										    return e.path == bind;
									    });
						if (prop_it == state_it->second.entries.end()) {
							continue;
						}
						PropertyValue candidate = prop_it->value;
						if (!coerce_control_value(ctrl, manifest, candidate)) {
							continue;
						}
						scene_.set_control_value(ctrl.key, candidate);
						snapshot_dirty_ = true;
						emit_event(StateChangedEvent{ctrl.key, bind, std::move(candidate),
									     origin});
						break;
					}
				}
			}
		}
	}

	if (!dropdown_matched && skip_control_key.empty()) {
		emit_event(StateChangedEvent{"", "state:" + std::string(state_name),
					     PropertyValue{std::string(state_name)}, origin});
	}
}

void Engine::reset_controls_in_tick(ChangeOrigin origin)
{
	if (!active_template_ || !active_template_->manifest.panel.has_value()) {
		return;
	}

	const Manifest &manifest = active_template_->manifest;
	for (const auto &sec : manifest.panel->sections) {
		for (const auto &ctrl : sec.controls) {
			if (ctrl.key.empty()) {
				continue;
			}
			auto def_val = resolve_control_default_value(ctrl, manifest);
			if (!def_val.has_value()) {
				continue;
			}
			std::string primary_path = apply_control_to_scene(scene_, ctrl, *def_val);
			emit_event(StateChangedEvent{ctrl.key, std::move(primary_path), std::move(*def_val), origin});
		}
	}
	snapshot_dirty_ = true;
	scene_.evaluate_transforms();
}

void Engine::apply_loaded_template(CmdApplyLoadedTemplate &cmd)
{
	if (!cmd.tpl) {
		return;
	}

	// Preserve existing live control values before replacing scene
	ControlValueMap preserved_controls;
	if (cmd.preserve_current_controls && active_template_) {
		preserved_controls = scene_.control_values();
	}

	// Reset animator (emits ClipFinished for any previously active clips)
	animator_.reset();

	active_template_ = cmd.tpl;
	active_directory_ = cmd.directory;

	// Step 1: LayerDef base values + SVG order/hierarchy
	scene_ = Scene::from_template(*active_template_, false);

	// Allow Renderer to inspect SVG rest bboxes and prepare textures before initial transforms
	if (template_applied_hook_) {
		template_applied_hook_(active_template_, std::move(cmd.prepared_assets), scene_);
	}

	// Step 2: Apply initialState via Animator::set_target
	animator_.set_target(&active_template_->manifest, &scene_, true);

	// Step 3: Apply panel defaults in manifest declaration order
	std::vector<Diagnostic> warnings = std::move(cmd.warnings);
	if (active_template_->manifest.panel.has_value()) {
		for (const auto &sec : active_template_->manifest.panel->sections) {
			for (const auto &ctrl : sec.controls) {
				if (ctrl.key.empty() || !ctrl.default_value.has_value()) {
					continue;
				}
				PropertyValue val = *ctrl.default_value;
				if (!coerce_control_value(ctrl, active_template_->manifest, val)) {
					continue;
				}
				apply_control_to_scene(scene_, ctrl, val);
			}
		}
	}

	// Step 4: Apply persisted values for meta.id, then preserved live values on reload
	const std::string &tpl_id = active_template_->manifest.meta.id;
	auto apply_saved_map = [&](const ControlValueMap &saved_map) {
		for (const auto &[k, raw_v] : saved_map) {
			const ControlDef *ctrl = find_control_def(active_template_->manifest, k);
			if (!ctrl || !ctrl->persist) {
				continue;
			}
			PropertyValue val = raw_v;
			if (!coerce_control_value(*ctrl, active_template_->manifest, val)) {
				warnings.push_back(
					Diagnostic{DiagnosticSeverity::Warning, "NXG-W004", "panel.controls." + k,
						   "discarded persisted value incompatible with control '" + k + "'"});
				continue;
			}
			apply_control_to_scene(scene_, *ctrl, val);
		}
	};

	auto it_tpl = cmd.persisted_by_template.find(tpl_id);
	if (it_tpl != cmd.persisted_by_template.end()) {
		apply_saved_map(it_tpl->second);
	}
	if (!preserved_controls.empty()) {
		apply_saved_map(preserved_controls);
	}

	last_clock_epoch_sec_ = -1;
	scene_.evaluate_transforms();
	++template_generation_;
	snapshot_dirty_ = true;

	emit_event(TemplateLoadedEvent{tpl_id, active_template_->manifest.meta.name, template_generation_,
				       std::move(warnings)});
}

void Engine::tick(float seconds)
{
	queue_.drain_into(drained_commands_);

	for (auto &cmd : drained_commands_) {
		std::visit(
			[&](auto &c) {
				using T = std::decay_t<decltype(c)>;
				if constexpr (std::is_same_v<T, CmdSetControl>) {
					apply_control_in_tick(c.key, std::move(c.value), c.origin, true);
				} else if constexpr (std::is_same_v<T, CmdToggleControl>) {
					if (active_template_) {
						const ControlDef *ctrl =
							find_control_def(active_template_->manifest, c.key);
						if (ctrl && ctrl->type == ControlType::Toggle) {
							bool cur_val = false;
							if (const PropertyValue *pv =
								    scene_.find_control_value(c.key)) {
								if (const auto *b = std::get_if<bool>(pv)) {
									cur_val = *b;
								}
							} else if (ctrl->default_value.has_value()) {
								if (const auto *b =
									    std::get_if<bool>(&*ctrl->default_value)) {
									cur_val = *b;
								}
							}
							apply_control_in_tick(c.key, PropertyValue{!cur_val}, c.origin,
									      true);
						}
					}
				} else if constexpr (std::is_same_v<T, CmdSetProperty>) {
					apply_property_in_tick(c.path, std::move(c.value), c.origin, true);
				} else if constexpr (std::is_same_v<T, CmdSetMany>) {
					for (auto &item : c.items) {
						if (item.is_property_path) {
							apply_property_in_tick(item.key_or_path, std::move(item.value),
									       c.origin, false);
						} else {
							apply_control_in_tick(item.key_or_path, std::move(item.value),
									      c.origin, false);
						}
					}
					if (active_template_) {
						scene_.evaluate_transforms();
					}
				} else if constexpr (std::is_same_v<T, CmdTake>) {
					for (auto &item : c.items) {
						if (item.is_property_path) {
							apply_property_in_tick(item.key_or_path, std::move(item.value),
									       c.origin, false);
						} else {
							apply_control_in_tick(item.key_or_path, std::move(item.value),
									      c.origin, false);
						}
					}
					if (active_template_) {
						scene_.evaluate_transforms();
						current_state_origin_ = ChangeOrigin::Action;
						animator_.run_action(c.action_name);
					}
				} else if constexpr (std::is_same_v<T, CmdApplyState>) {
					if (active_template_) {
						current_state_origin_ = c.origin;
						animator_.apply_state(c.state_name);
						current_state_origin_ = ChangeOrigin::Action;
					}
				} else if constexpr (std::is_same_v<T, CmdRunAction>) {
					if (active_template_) {
						current_state_origin_ = ChangeOrigin::Action;
						animator_.run_action(c.action_name);
					}
				} else if constexpr (std::is_same_v<T, CmdPlay>) {
					if (active_template_) {
						animator_.play(c.clip_name);
					}
				} else if constexpr (std::is_same_v<T, CmdStop>) {
					if (active_template_) {
						animator_.stop(c.clip_name);
					}
				} else if constexpr (std::is_same_v<T, CmdApplyLoadedTemplate>) {
					if (c.request_id >= min_valid_request_id_) {
						min_valid_request_id_ = c.request_id;
						apply_loaded_template(c);
					}
				} else if constexpr (std::is_same_v<T, CmdReportTemplateError>) {
					if (c.request_id >= min_valid_request_id_) {
						min_valid_request_id_ = c.request_id;
						emit_event(TemplateErrorEvent{std::move(c.errors)});
					}
				} else if constexpr (std::is_same_v<T, CmdClearTemplate>) {
					min_valid_request_id_ = std::max(min_valid_request_id_, c.request_id + 1);
					clear_active_template_on_tick();
				} else if constexpr (std::is_same_v<T, CmdResetOnShow>) {
					if (active_template_) {
						animator_.set_target(&active_template_->manifest, &scene_, true);
						snapshot_dirty_ = true;
					}
				} else if constexpr (std::is_same_v<T, CmdResetControls>) {
					reset_controls_in_tick(c.origin);
				}
			},
			cmd);
	}
	drained_commands_.clear();

	if (active_template_) {
		if (scene_.has_clock_layers()) {
			update_clock_layers_in_tick();
		}
		current_state_origin_ = ChangeOrigin::Action;
		animator_.tick(static_cast<double>(seconds));
		if (scene_.transforms_dirty()) {
			scene_.evaluate_transforms();
		}
	}

	++tick_index_;
	tick_count_.store(tick_index_, std::memory_order_relaxed);
	if (snapshot_dirty_) {
		publish_snapshot_unlocked();
		snapshot_dirty_ = false;
	}
	dispatch_pending_events();
}

} // namespace naxtv::gc

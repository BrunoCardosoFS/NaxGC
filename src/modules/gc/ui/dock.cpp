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

#include "modules/gc/ui/dock.hpp"

#include <mutex>

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QClipboard>
#include <QFontDatabase>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMetaObject>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "platform/ui/collapsible_section.hpp"
#include "modules/gc/ui/instance_selector.hpp"

namespace naxtv::gc::ui {

using naxtv::ui::CollapsibleSection;

namespace {

constexpr const char *kDockId = "naxtv_gc_dock";
QPointer<GcDock> g_dock_instance;

QString to_qstring(const std::string &s)
{
	return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
}

QString format_diagnostics_list(const std::vector<Diagnostic> &diags)
{
	QString text;
	for (std::size_t i = 0; i < diags.size(); ++i) {
		if (i > 0) {
			text += QLatin1Char('\n');
		}
		text += QStringLiteral("• ") + to_qstring(diags[i].format());
	}
	return text;
}

class DockRegistryWatcher final : public SourceRegistryListener {
public:
	explicit DockRegistryWatcher(std::function<void(uint64_t)> on_path_changed)
		: on_path_changed_(std::move(on_path_changed))
	{
	}

	void on_source_added(uint64_t) override {}
	void on_source_removed(uint64_t) override {}
	void on_source_renamed(uint64_t, const std::string &) override {}
	void on_source_template_path_changed(uint64_t instance_id, const std::string &) override
	{
		if (on_path_changed_) {
			on_path_changed_(instance_id);
		}
	}

private:
	std::function<void(uint64_t)> on_path_changed_;
};

} // namespace

class GcDock::DockEventRelay final : public EventSink {
public:
	explicit DockEventRelay(GcDock *owner) : owner_(owner) {}

	void set_instance_id(uint64_t id)
	{
		std::lock_guard<std::mutex> lock(mutex_);
		instance_id_ = id;
	}

	void detach()
	{
		std::lock_guard<std::mutex> lock(mutex_);
		owner_ = nullptr;
	}

	void on_engine_event(const EngineEvent &event) override
	{
		if (!std::holds_alternative<StateChangedEvent>(event) &&
		    !std::holds_alternative<TemplateLoadedEvent>(event) &&
		    !std::holds_alternative<TemplateErrorEvent>(event)) {
			return;
		}
		std::lock_guard<std::mutex> lock(mutex_);
		if (!owner_) {
			return;
		}
		const uint64_t id = instance_id_;
		GcDock *target = owner_;
		QMetaObject::invokeMethod(
			target, [target, id, event]() { target->handle_engine_event_on_ui(id, event); },
			Qt::QueuedConnection);
	}

private:
	std::mutex mutex_;
	GcDock *owner_{nullptr};
	uint64_t instance_id_{0};
};

GcDock::GcDock(QWidget *parent) : QWidget(parent), event_relay_(std::make_shared<DockEventRelay>(this))
{
	setObjectName(QStringLiteral("GcDock"));
	setMinimumWidth(260);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(6);

	// Collapsible top header section ("NaxTV GC") containing instance selector, Reload, Properties, title & Reset
	header_section_ = new CollapsibleSection(QStringLiteral("NaxTV GC"), 1, true, this);
	auto *header_content = new QWidget(header_section_);
	auto *header_layout = new QVBoxLayout(header_content);
	header_layout->setContentsMargins(0, 0, 0, 0);
	header_layout->setSpacing(6);

	// Top bar: Instance Selector + Reload + Properties
	auto *top_bar = new QHBoxLayout();
	top_bar->setContentsMargins(0, 0, 0, 0);
	top_bar->setSpacing(4);

	selector_ = new InstanceSelector(header_content);
	reload_btn_ = new QPushButton(QStringLiteral("Reload"), header_content);
	reload_btn_->setToolTip(QStringLiteral("Reload active template from disk"));
	properties_btn_ = new QPushButton(QStringLiteral("Properties"), header_content);
	properties_btn_->setToolTip(QStringLiteral("Open OBS source properties"));

	top_bar->addWidget(selector_, 1);
	top_bar->addWidget(reload_btn_, 0);
	top_bar->addWidget(properties_btn_, 0);
	header_layout->addLayout(top_bar);

	// Template title row + Reset button
	auto *title_bar = new QHBoxLayout();
	title_bar->setContentsMargins(0, 0, 0, 0);
	title_bar->setSpacing(4);

	template_title_label_ = new QLabel(header_content);
	template_title_label_->setStyleSheet(QStringLiteral("QLabel { font-weight: 600; padding: 2px 0; }"));
	template_title_label_->setWordWrap(true);

	reset_btn_ = new QPushButton(QStringLiteral("Reset"), header_content);
	reset_btn_->setToolTip(QStringLiteral("Reset controls to template defaults"));
	reset_btn_->setVisible(false);
	reset_btn_->setEnabled(false);

	title_bar->addWidget(template_title_label_, 1);
	title_bar->addWidget(reset_btn_, 0);
	header_layout->addLayout(title_bar);

	header_section_->add_control_widget(header_content, true);
	root->addWidget(header_section_);

	auto build_diagnostic_banner = [this](QFrame *&banner, QLabel *&title_lbl, QPushButton *&copy_btn,
					      QLabel *&body_lbl, const QString &frame_style, int max_scroll_height,
					      const QString &copy_tooltip) {
		banner = new QFrame(this);
		banner->setFrameShape(QFrame::StyledPanel);
		banner->setStyleSheet(frame_style);
		auto *lay = new QVBoxLayout(banner);
		lay->setContentsMargins(6, 6, 6, 6);
		lay->setSpacing(4);

		auto *hdr = new QHBoxLayout();
		hdr->setContentsMargins(0, 0, 0, 0);
		hdr->setSpacing(4);

		title_lbl = new QLabel(banner);
		title_lbl->setStyleSheet(QStringLiteral("QLabel { font-weight: 600; background: transparent; }"));
		copy_btn = new QPushButton(QStringLiteral("Copy"), banner);
		copy_btn->setToolTip(copy_tooltip);
		copy_btn->setCursor(Qt::PointingHandCursor);
		copy_btn->setStyleSheet(QStringLiteral("QPushButton { padding: 1px 8px; font-size: 11px; }"));
		hdr->addWidget(title_lbl, 1);
		hdr->addWidget(copy_btn, 0);
		lay->addLayout(hdr);

		auto *scroll = new QScrollArea(banner);
		scroll->setWidgetResizable(true);
		scroll->setFrameShape(QFrame::NoFrame);
		scroll->setMaximumHeight(max_scroll_height);
		scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));
		scroll->viewport()->setAutoFillBackground(false);

		body_lbl = new QLabel(scroll);
		body_lbl->setWordWrap(true);
		body_lbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);
		body_lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
		body_lbl->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
		body_lbl->setStyleSheet(QStringLiteral("QLabel { background: transparent; font-size: 11px; }"));
		scroll->setWidget(body_lbl);

		lay->addWidget(scroll);
		banner->setVisible(false);
	};

	// Error banner
	build_diagnostic_banner(
		error_banner_, error_title_label_, error_copy_btn_, error_label_,
		QStringLiteral("QFrame { background-color: rgba(201, 60, 55, 0.18); border: 1px solid #c93c37; "
			       "border-radius: 4px; }"),
		150, QStringLiteral("Copy validation errors to clipboard"));
	connect(error_copy_btn_, &QPushButton::clicked, this, [this]() {
		if (QClipboard *cb = QGuiApplication::clipboard()) {
			cb->setText(last_error_text_);
		}
	});
	root->addWidget(error_banner_);

	// Warning banner
	build_diagnostic_banner(
		warning_banner_, warning_title_label_, warning_copy_btn_, warning_label_,
		QStringLiteral("QFrame { background-color: rgba(210, 153, 34, 0.18); border: 1px solid #d29922; "
			       "border-radius: 4px; }"),
		100, QStringLiteral("Copy validation warnings to clipboard"));
	connect(warning_copy_btn_, &QPushButton::clicked, this, [this]() {
		if (QClipboard *cb = QGuiApplication::clipboard()) {
			cb->setText(last_warning_text_);
		}
	});
	root->addWidget(warning_banner_);

	// Scrollable panel body
	scroll_area_ = new QScrollArea(this);
	scroll_area_->setWidgetResizable(true);
	scroll_area_->setFrameShape(QFrame::NoFrame);

	body_host_ = new QWidget(scroll_area_);
	body_layout_ = new QVBoxLayout(body_host_);
	body_layout_->setContentsMargins(0, 2, 0, 0);
	body_layout_->setSpacing(8);
	scroll_area_->setWidget(body_host_);
	root->addWidget(scroll_area_, 1);

	connect(selector_, &InstanceSelector::selection_changed, this, &GcDock::on_instance_selected);
	connect(reload_btn_, &QPushButton::clicked, this, &GcDock::on_reload_clicked);
	connect(properties_btn_, &QPushButton::clicked, this, &GcDock::on_properties_clicked);
	connect(reset_btn_, &QPushButton::clicked, this, &GcDock::on_reset_clicked);

	registry_listener_ = new DockRegistryWatcher([this](uint64_t id) {
		QMetaObject::invokeMethod(this, [this, id]() { on_template_path_changed(id); }, Qt::QueuedConnection);
	});
	SourceRegistry::instance().subscribe(registry_listener_);

	on_instance_selected(selector_->current_instance_id());
}

GcDock::~GcDock()
{
	if (registry_listener_) {
		SourceRegistry::instance().unsubscribe(registry_listener_);
		delete registry_listener_;
		registry_listener_ = nullptr;
	}
	if (current_engine_ && event_relay_) {
		current_engine_->unsubscribe(event_relay_.get());
	}
	if (event_relay_) {
		event_relay_->detach();
	}
	clear_panel_bindings();
}

void GcDock::clear_panel_bindings()
{
	for (auto &b : bindings_) {
		if (b.cancel_pending) {
			b.cancel_pending();
		}
	}
	bindings_.clear();
	if (!body_layout_) {
		return;
	}
	while (QLayoutItem *item = body_layout_->takeAt(0)) {
		if (QWidget *w = item->widget()) {
			w->deleteLater();
		}
		delete item;
	}
}

void GcDock::on_instance_selected(uint64_t instance_id)
{
	if (current_engine_ && event_relay_) {
		current_engine_->unsubscribe(event_relay_.get());
	}
	current_engine_.reset();
	current_record_.reset();
	current_instance_id_ = instance_id;

	if (event_relay_) {
		event_relay_->set_instance_id(instance_id);
	}

	if (instance_id != 0) {
		current_record_ = SourceRegistry::instance().find_by_id(instance_id);
		if (current_record_) {
			current_engine_ = current_record_->engine;
			if (current_engine_ && event_relay_) {
				current_engine_->subscribe(event_relay_.get());
			}
		}
	}

	rebuild_from_active_source();
}

void GcDock::on_template_path_changed(uint64_t instance_id)
{
	if (instance_id == current_instance_id_) {
		rebuild_from_active_source();
	}
}

void GcDock::on_reload_clicked()
{
	if (!current_engine_) {
		return;
	}
	for (auto &b : bindings_) {
		if (b.flush_pending) {
			b.flush_pending();
		}
	}
	auto res = current_engine_->reload_template();
	if (res.is_err()) {
		update_error_banner({Diagnostic{DiagnosticSeverity::Error, res.error().code, "", res.error().message}});
	}
}

void GcDock::on_properties_clicked()
{
	if (!current_record_) {
		return;
	}
	obs_source_t *src = current_record_->acquire_source();
	if (src) {
		obs_frontend_open_source_properties(src);
		obs_source_release(src);
	}
}

void GcDock::on_reset_clicked()
{
	if (!current_engine_) {
		return;
	}
	for (auto &b : bindings_) {
		if (b.flush_pending) {
			b.flush_pending();
		}
	}
	auto res = current_engine_->reset_controls(ChangeOrigin::Ui);
	if (res.is_err()) {
		blog(LOG_WARNING, "[NaxTV][GC] Failed to reset controls: %s", res.error().message.c_str());
	}
}

void GcDock::set_body_message(const QString &message, bool show_properties_btn)
{
	clear_panel_bindings();

	auto *box = new QWidget(body_host_);
	auto *lay = new QVBoxLayout(box);
	lay->setContentsMargins(6, 12, 6, 12);
	lay->setSpacing(10);

	auto *lbl = new QLabel(message, box);
	lbl->setWordWrap(true);
	lbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	lay->addWidget(lbl);

	if (show_properties_btn) {
		auto *btn = new QPushButton(QStringLiteral("Open Source Properties"), box);
		connect(btn, &QPushButton::clicked, this, &GcDock::on_properties_clicked);
		lay->addWidget(btn, 0, Qt::AlignLeft);
	}
	lay->addStretch(1);

	body_layout_->addWidget(box);
}

void GcDock::update_error_banner(const std::vector<Diagnostic> &errors)
{
	if (errors.empty()) {
		error_banner_->setVisible(false);
		error_title_label_->clear();
		error_label_->clear();
		last_error_text_.clear();
		return;
	}
	const QString heading = QStringLiteral("Template validation error (%1):").arg(errors.size());
	const QString list = format_diagnostics_list(errors);
	error_title_label_->setText(heading);
	error_label_->setText(list);
	last_error_text_ = heading + QLatin1Char('\n') + list;
	error_banner_->setVisible(true);
}

void GcDock::update_warning_banner(const std::vector<Diagnostic> &warnings)
{
	if (warnings.empty()) {
		warning_banner_->setVisible(false);
		warning_title_label_->clear();
		warning_label_->clear();
		last_warning_text_.clear();
		return;
	}
	const QString heading = QStringLiteral("Warnings (%1):").arg(warnings.size());
	const QString list = format_diagnostics_list(warnings);
	warning_title_label_->setText(heading);
	warning_label_->setText(list);
	last_warning_text_ = heading + QLatin1Char('\n') + list;
	warning_banner_->setVisible(true);
}

void GcDock::rebuild_from_active_source()
{
	if (!current_record_ || !current_engine_) {
		reload_btn_->setEnabled(false);
		properties_btn_->setEnabled(false);
		reset_btn_->setEnabled(false);
		reset_btn_->setVisible(false);
		template_title_label_->setText(QStringLiteral("No NaxTV GC source selected"));
		update_error_banner({});
		update_warning_banner({});
		set_body_message(
			QStringLiteral("Add a \"NaxTV GC\" source to any OBS scene to control its template here."), false);
		return;
	}

	properties_btn_->setEnabled(true);
	const std::string tpl_path = current_record_->get_template_path();
	const auto tpl = current_engine_->active_template();
	const auto snap = current_engine_->snapshot();
	const auto errors = current_record_->get_errors();
	const auto warnings = current_record_->get_warnings();

	reload_btn_->setEnabled(!tpl_path.empty() || tpl != nullptr);
	update_error_banner(errors);
	update_warning_banner(warnings);

	if (!tpl) {
		reset_btn_->setEnabled(false);
		reset_btn_->setVisible(false);
		if (tpl_path.empty()) {
			template_title_label_->setText(QStringLiteral("No template selected"));
			set_body_message(QStringLiteral(
						 "No template folder configured. Open Source Properties and select a "
						 "folder containing manifest.json and layout.svg."),
					 true);
		} else if (current_engine_->is_loading_template()) {
			template_title_label_->setText(QStringLiteral("Loading template..."));
			set_body_message(QStringLiteral("Loading and validating template package..."), false);
		} else {
			template_title_label_->setText(QStringLiteral("Template failed to load"));
			set_body_message(QStringLiteral(
						 "Fix the errors listed above and click Reload, or choose another "
						 "template in Source Properties."),
					 true);
		}
		return;
	}

	std::string header_title = tpl->manifest.meta.name;
	if (tpl->manifest.panel.has_value() && !tpl->manifest.panel->title.empty()) {
		header_title = tpl->manifest.panel->title;
	}
	template_title_label_->setText(to_qstring(header_title));

	clear_panel_bindings();

	if (!tpl->manifest.panel.has_value() || tpl->manifest.panel->sections.empty()) {
		reset_btn_->setEnabled(false);
		reset_btn_->setVisible(false);
		set_body_message(QStringLiteral("Template loaded (no panel controls defined in manifest)."), false);
		return;
	}

	const ControlValueMap initial_vals = snap ? snap->controls : ControlValueMap{};
	std::vector<Diagnostic> ui_warnings = warnings;

	PanelBuildResult built = build_panel_ui(*tpl->manifest.panel, initial_vals, current_engine_, body_host_,
						[&ui_warnings](const std::string &msg) {
							blog(LOG_WARNING, "[NaxTV][GC] %s", msg.c_str());
							ui_warnings.push_back(Diagnostic{DiagnosticSeverity::Warning,
											 "NXG-W000", "panel", msg});
						});

	bindings_ = std::move(built.bindings);
	const bool has_bindings = !bindings_.empty();
	reset_btn_->setVisible(has_bindings);
	reset_btn_->setEnabled(has_bindings);
	if (built.container) {
		body_layout_->addWidget(built.container);
	}
	update_warning_banner(ui_warnings);
}

void GcDock::handle_engine_event_on_ui(uint64_t instance_id, const EngineEvent &event)
{
	if (instance_id != current_instance_id_ || !current_engine_) {
		return;
	}

	std::visit(
		[this](const auto &ev) {
			using T = std::decay_t<decltype(ev)>;
			if constexpr (std::is_same_v<T, StateChangedEvent>) {
				if (ev.key.empty()) {
					return;
				}
				for (const auto &b : bindings_) {
					if (b.key == ev.key && b.apply_external_value) {
						b.apply_external_value(ev.value);
					}
				}
			} else if constexpr (std::is_same_v<T, TemplateLoadedEvent>) {
				rebuild_from_active_source();
			} else if constexpr (std::is_same_v<T, TemplateErrorEvent>) {
				update_error_banner(ev.errors);
				if (!current_engine_->active_template()) {
					rebuild_from_active_source();
				}
			}
		},
		event);
}

void register_dock()
{
	if (g_dock_instance) {
		return;
	}
	auto *main_win = static_cast<QWidget *>(obs_frontend_get_main_window());
	auto *dock = new GcDock(main_win);
	if (!obs_frontend_add_dock_by_id(kDockId, "NaxTV - GC", dock)) {
		blog(LOG_WARNING, "[NaxTV][GC] Failed to register Qt dock via obs_frontend_add_dock_by_id");
		delete dock;
		return;
	}
	g_dock_instance = dock;
	blog(LOG_INFO, "[NaxTV][GC] Control panel dock registered");
}

void unregister_dock()
{
	obs_frontend_remove_dock(kDockId);
	g_dock_instance.clear();
}

} // namespace naxtv::gc::ui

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
#include <memory>
#include <vector>

#include <QWidget>

#include "modules/gc/core/engine/engine.hpp"
#include "modules/gc/core/engine/engine_types.hpp"
#include "modules/gc/obs/source_registry.hpp"
#include "modules/gc/ui/control_factory.hpp"

class QFrame;
class QLabel;
class QPushButton;
class QScrollArea;
class QVBoxLayout;

namespace naxtv::ui {
class CollapsibleSection;
}

namespace naxtv::gc::ui {

class InstanceSelector;

class GcDock : public QWidget {
	Q_OBJECT

public:
	explicit GcDock(QWidget *parent = nullptr);
	~GcDock() override;

	void handle_engine_event_on_ui(uint64_t instance_id, const EngineEvent &event);

private:
	class DockEventRelay;

	void on_instance_selected(uint64_t instance_id);
	void on_reload_clicked();
	void on_properties_clicked();
	void on_reset_clicked();
	void on_template_path_changed(uint64_t instance_id);

	void rebuild_from_active_source();
	void set_body_message(const QString &message, bool show_properties_btn);
	void update_error_banner(const std::vector<Diagnostic> &errors);
	void update_warning_banner(const std::vector<Diagnostic> &warnings);
	void clear_panel_bindings();

	naxtv::ui::CollapsibleSection *header_section_{nullptr};
	InstanceSelector *selector_{nullptr};
	QPushButton *reload_btn_{nullptr};
	QPushButton *properties_btn_{nullptr};
	QPushButton *reset_btn_{nullptr};
	QLabel *template_title_label_{nullptr};

	QFrame *error_banner_{nullptr};
	QLabel *error_title_label_{nullptr};
	QPushButton *error_copy_btn_{nullptr};
	QLabel *error_label_{nullptr};
	QString last_error_text_;

	QFrame *warning_banner_{nullptr};
	QLabel *warning_title_label_{nullptr};
	QPushButton *warning_copy_btn_{nullptr};
	QLabel *warning_label_{nullptr};
	QString last_warning_text_;

	QScrollArea *scroll_area_{nullptr};
	QWidget *body_host_{nullptr};
	QVBoxLayout *body_layout_{nullptr};

	uint64_t current_instance_id_{0};
	std::shared_ptr<SourceRecord> current_record_;
	std::shared_ptr<Engine> current_engine_;
	std::shared_ptr<DockEventRelay> event_relay_;
	std::vector<BoundControlWidget> bindings_;

	SourceRegistryListener *registry_listener_{nullptr};
};

void register_dock();
void unregister_dock();

} // namespace naxtv::gc::ui

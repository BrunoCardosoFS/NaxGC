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
#include <string>

#include <QWidget>

#include "modules/gc/obs/source_registry.hpp"

class QComboBox;

namespace naxtv::gc::ui {

class InstanceSelector : public QWidget, public SourceRegistryListener {
	Q_OBJECT

public:
	explicit InstanceSelector(QWidget *parent = nullptr);
	~InstanceSelector() override;

	uint64_t current_instance_id() const;
	void refresh();

signals:
	void selection_changed(uint64_t instance_id);

public:
	// SourceRegistryListener (may be invoked from non-UI threads)
	void on_source_added(uint64_t instance_id) override;
	void on_source_removed(uint64_t instance_id) override;
	void on_source_renamed(uint64_t instance_id, const std::string &new_name) override;
	void on_source_template_path_changed(uint64_t instance_id, const std::string &new_path) override;

private:
	void schedule_refresh(uint64_t preferred_id = 0, uint64_t fallback_if_empty = 0);
	void rebuild_combo(uint64_t preferred_id);

	QComboBox *combo_{nullptr};
	uint64_t last_emitted_id_{0};
};

} // namespace naxtv::gc::ui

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

#include "modules/gc/ui/instance_selector.hpp"

#include <QComboBox>
#include <QHBoxLayout>
#include <QMetaObject>
#include <QSignalBlocker>

namespace naxtv::gc::ui {

InstanceSelector::InstanceSelector(QWidget *parent) : QWidget(parent)
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	combo_ = new QComboBox(this);
	combo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	combo_->setMinimumContentsLength(12);
	combo_->setToolTip(QStringLiteral("Select target NaxTV GC source instance"));
	layout->addWidget(combo_, 1);

	connect(combo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
		const uint64_t id = (idx >= 0) ? combo_->itemData(idx).toULongLong() : 0;
		if (id != last_emitted_id_) {
			last_emitted_id_ = id;
			emit selection_changed(id);
		}
	});

	SourceRegistry::instance().subscribe(this);
	rebuild_combo(0);
}

InstanceSelector::~InstanceSelector()
{
	SourceRegistry::instance().unsubscribe(this);
}

uint64_t InstanceSelector::current_instance_id() const
{
	const int idx = combo_->currentIndex();
	return (idx >= 0) ? combo_->itemData(idx).toULongLong() : 0;
}

void InstanceSelector::refresh()
{
	rebuild_combo(current_instance_id());
}

void InstanceSelector::on_source_added(uint64_t instance_id)
{
	schedule_refresh(0, instance_id);
}

void InstanceSelector::on_source_removed(uint64_t instance_id)
{
	(void)instance_id;
	schedule_refresh(0, 0);
}

void InstanceSelector::on_source_renamed(uint64_t instance_id, const std::string &new_name)
{
	(void)instance_id;
	(void)new_name;
	schedule_refresh(0, 0);
}

void InstanceSelector::on_source_template_path_changed(uint64_t instance_id, const std::string &new_path)
{
	(void)instance_id;
	(void)new_path;
	schedule_refresh(0, 0);
}

void InstanceSelector::schedule_refresh(uint64_t preferred_id, uint64_t fallback_if_empty)
{
	QMetaObject::invokeMethod(
		this,
		[this, preferred_id, fallback_if_empty]() {
			const uint64_t cur_id = current_instance_id();
			const uint64_t keep_id = (preferred_id != 0) ? preferred_id
								     : (cur_id != 0 ? cur_id : fallback_if_empty);
			rebuild_combo(keep_id);
		},
		Qt::QueuedConnection);
}

void InstanceSelector::rebuild_combo(uint64_t preferred_id)
{
	const auto sources = SourceRegistry::instance().list_sources();

	{
		const QSignalBlocker blocker(combo_);
		combo_->clear();
		if (sources.empty()) {
			combo_->addItem(QStringLiteral("(No NaxTV GC sources)"), QVariant::fromValue<qulonglong>(0));
			combo_->setEnabled(false);
		} else {
			combo_->setEnabled(true);
			int target_idx = 0;
			for (int i = 0; i < static_cast<int>(sources.size()); ++i) {
				const auto &rec = sources[static_cast<std::size_t>(i)];
				const std::string raw_name = rec->get_name();
				const QString label =
					raw_name.empty() ? QStringLiteral("NaxTV GC #%1").arg(rec->instance_id)
							 : QString::fromUtf8(raw_name.data(),
									     static_cast<qsizetype>(raw_name.size()));
				combo_->addItem(label, QVariant::fromValue<qulonglong>(rec->instance_id));
				if (rec->instance_id == preferred_id) {
					target_idx = i;
				}
			}
			combo_->setCurrentIndex(target_idx);
		}
	}

	const uint64_t now_id = current_instance_id();
	if (now_id != last_emitted_id_) {
		last_emitted_id_ = now_id;
		emit selection_changed(now_id);
	}
}

} // namespace naxtv::gc::ui

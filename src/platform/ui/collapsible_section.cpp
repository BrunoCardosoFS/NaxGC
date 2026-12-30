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

#include "platform/ui/collapsible_section.hpp"

#include <algorithm>

#include <QGridLayout>
#include <QSizePolicy>
#include <QToolButton>
#include <QVBoxLayout>

namespace naxtv::ui {

CollapsibleSection::CollapsibleSection(const QString &title, int columns, bool collapsed, QWidget *parent)
	: QWidget(parent),
	  columns_(std::clamp(columns, 1, 3)),
	  collapsed_(collapsed)
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(4);

	header_btn_ = new QToolButton(this);
	header_btn_->setText(title);
	header_btn_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	header_btn_->setCheckable(true);
	header_btn_->setAutoRaise(true);
	header_btn_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	header_btn_->setStyleSheet(
		QStringLiteral("QToolButton { font-weight: 600; text-align: left; padding: 4px 2px; }"));

	content_widget_ = new QWidget(this);
	grid_ = new QGridLayout(content_widget_);
	grid_->setContentsMargins(4, 2, 4, 6);
	grid_->setHorizontalSpacing(8);
	grid_->setVerticalSpacing(6);
	for (int c = 0; c < columns_; ++c) {
		grid_->setColumnStretch(c, 1);
	}

	root->addWidget(header_btn_);
	root->addWidget(content_widget_);

	connect(header_btn_, &QToolButton::clicked, this, [this](bool checked) { set_collapsed(!checked); });

	update_header_state();
}

void CollapsibleSection::set_collapsed(bool collapsed)
{
	if (collapsed_ == collapsed) {
		return;
	}
	collapsed_ = collapsed;
	update_header_state();
}

void CollapsibleSection::update_header_state()
{
	header_btn_->setChecked(!collapsed_);
	header_btn_->setArrowType(collapsed_ ? Qt::RightArrow : Qt::DownArrow);
	content_widget_->setVisible(!collapsed_);
}

void CollapsibleSection::add_control_widget(QWidget *widget, bool full_row)
{
	if (!widget || !grid_) {
		return;
	}

	if (full_row || columns_ == 1) {
		if (cursor_col_ != 0) {
			++cursor_row_;
			cursor_col_ = 0;
		}
		grid_->addWidget(widget, cursor_row_, 0, 1, columns_);
		++cursor_row_;
		cursor_col_ = 0;
		return;
	}

	grid_->addWidget(widget, cursor_row_, cursor_col_, 1, 1);
	++cursor_col_;
	if (cursor_col_ >= columns_) {
		cursor_col_ = 0;
		++cursor_row_;
	}
}

} // namespace naxtv::ui

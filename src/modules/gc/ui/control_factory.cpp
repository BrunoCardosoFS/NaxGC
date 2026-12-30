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

#include "modules/gc/ui/control_factory.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

#include <QCheckBox>
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

#include "common/util/color.hpp"
#include "platform/ui/collapsible_section.hpp"

namespace naxtv::gc::ui {

using naxtv::ui::CollapsibleSection;

namespace {

constexpr int kTextDebounceMs = 75;

QString to_qstring(const std::string &s)
{
	return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
}

int decimals_from_step(double step)
{
	if (!std::isfinite(step) || step <= 0.0) {
		return 2;
	}
	int dec = 0;
	double scaled = step;
	while (dec < 4 && std::abs(scaled - std::round(scaled)) > 1e-6) {
		scaled *= 10.0;
		++dec;
	}
	return dec;
}

Color qcolor_to_naxtv(const QColor &qc)
{
	return Color{
		static_cast<uint8_t>(std::clamp(qc.red(), 0, 255)),
		static_cast<uint8_t>(std::clamp(qc.green(), 0, 255)),
		static_cast<uint8_t>(std::clamp(qc.blue(), 0, 255)),
		static_cast<uint8_t>(std::clamp(qc.alpha(), 0, 255)),
	};
}

QColor naxtv_to_qcolor(const Color &c)
{
	return QColor(c.r, c.g, c.b, c.a);
}

void update_color_button_visual(QPushButton *btn, const Color &c)
{
	const QColor qc = naxtv_to_qcolor(c);
	QPixmap swatch(16, 16);
	swatch.fill(qc);
	btn->setIcon(QIcon(swatch));
	const QString hex = to_qstring(c.to_hex_string()).toUpper();
	btn->setText(hex);
	btn->setProperty("naxtvColorHex", hex);
}

QWidget *wrap_labeled_field(const QString &label_text, QWidget *field_widget, QWidget *parent)
{
	if (label_text.isEmpty()) {
		return field_widget;
	}
	auto *wrapper = new QWidget(parent);
	auto *layout = new QVBoxLayout(wrapper);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(3);

	auto *lbl = new QLabel(label_text, wrapper);
	lbl->setBuddy(field_widget);
	layout->addWidget(lbl);
	layout->addWidget(field_widget);
	return wrapper;
}

std::optional<PropertyValue> resolve_initial_value(const ControlDef &def, const ControlValueMap &initial_values)
{
	if (!def.key.empty()) {
		auto it = initial_values.find(def.key);
		if (it != initial_values.end()) {
			return it->second;
		}
	}
	return def.default_value;
}

class MultilineTextFilter final : public QObject {
public:
	MultilineTextFilter(std::function<void()> on_flush, std::function<void()> on_submit, QObject *parent)
		: QObject(parent),
		  on_flush_(std::move(on_flush)),
		  on_submit_(std::move(on_submit))
	{
	}

protected:
	bool eventFilter(QObject *obj, QEvent *event) override
	{
		if (event->type() == QEvent::FocusOut) {
			if (on_flush_) {
				on_flush_();
			}
		} else if (event->type() == QEvent::KeyPress) {
			auto *ke = static_cast<QKeyEvent *>(event);
			const bool ctrl = (ke->modifiers() & Qt::ControlModifier) != 0;
			const bool enter = (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter);
			if (ctrl && enter) {
				if (on_flush_) {
					on_flush_();
				}
				if (on_submit_) {
					on_submit_();
				}
				return true;
			}
		}
		return QObject::eventFilter(obj, event);
	}

private:
	std::function<void()> on_flush_;
	std::function<void()> on_submit_;
};

void build_text_control(const ControlDef &def, const std::optional<PropertyValue> &init_val,
			std::weak_ptr<Engine> engine, CollapsibleSection *section,
			std::vector<BoundControlWidget> &bindings,
			const std::shared_ptr<std::vector<std::function<void()>>> &flush_all, QWidget *&prev_focusable)
{
	QString initial_text;
	if (init_val.has_value()) {
		if (const auto *s = std::get_if<std::string>(&*init_val)) {
			initial_text = to_qstring(*s);
		}
	}

	const std::string key = def.key;
	const std::optional<std::string> submit_action = def.submit_action;

	if (!def.multiline) {
		auto *edit = new QLineEdit(section);
		edit->setText(initial_text);
		if (!def.placeholder.empty()) {
			edit->setPlaceholderText(to_qstring(def.placeholder));
		}
		if (def.max_length.has_value()) {
			edit->setMaxLength(*def.max_length);
		}
		if (!def.tooltip.empty()) {
			edit->setToolTip(to_qstring(def.tooltip));
		}

		auto *debounce = new QTimer(edit);
		debounce->setSingleShot(true);
		debounce->setInterval(kTextDebounceMs);

		auto send_now = [edit, key, engine]() {
			if (auto eng = engine.lock()) {
				eng->set_control(key, edit->text().toStdString(), ChangeOrigin::Ui);
			}
		};

		auto flush_pending = [debounce, send_now]() {
			if (debounce->isActive()) {
				debounce->stop();
				send_now();
			}
		};

		if (flush_all) {
			QPointer<QLineEdit> safe_edit(edit);
			flush_all->push_back([safe_edit, flush_pending]() {
				if (safe_edit) {
					flush_pending();
				}
			});
		}

		QObject::connect(debounce, &QTimer::timeout, edit, send_now);
		QObject::connect(edit, &QLineEdit::textEdited, edit, [debounce]() { debounce->start(); });
		QObject::connect(edit, &QLineEdit::editingFinished, edit, flush_pending);
		QObject::connect(edit, &QLineEdit::returnPressed, edit, [debounce, send_now, submit_action, engine]() {
			if (debounce->isActive()) {
				debounce->stop();
			}
			send_now();
			if (submit_action.has_value() && !submit_action->empty()) {
				if (auto eng = engine.lock()) {
					eng->run_action(*submit_action, ChangeOrigin::Ui);
				}
			}
		});

		QWidget *cell = wrap_labeled_field(to_qstring(def.label), edit, section);
		section->add_control_widget(cell, def.full_row);

		if (prev_focusable) {
			QWidget::setTabOrder(prev_focusable, edit);
		}
		prev_focusable = edit;

		BoundControlWidget bound;
		bound.key = key;
		bound.type = ControlType::Text;
		bound.widget = edit;
		bound.flush_pending = flush_pending;
		bound.cancel_pending = [debounce]() {
			debounce->stop();
		};
		bound.apply_external_value = [edit, debounce](const PropertyValue &v) {
			if (const auto *s = std::get_if<std::string>(&v)) {
				debounce->stop();
				const QString qs = to_qstring(*s);
				if (edit->text() != qs) {
					const QSignalBlocker blocker(edit);
					edit->setText(qs);
				}
			}
		};
		bindings.push_back(std::move(bound));
		return;
	}

	// Multiline text
	auto *edit = new QPlainTextEdit(section);
	edit->setPlainText(initial_text);
	edit->setMinimumHeight(68);
	edit->setMaximumHeight(110);
	edit->setTabChangesFocus(true);
	if (!def.placeholder.empty()) {
		edit->setPlaceholderText(to_qstring(def.placeholder));
	}
	if (!def.tooltip.empty()) {
		edit->setToolTip(to_qstring(def.tooltip));
	}

	auto *debounce = new QTimer(edit);
	debounce->setSingleShot(true);
	debounce->setInterval(kTextDebounceMs);

	auto send_now = [edit, key, engine]() {
		if (auto eng = engine.lock()) {
			eng->set_control(key, edit->toPlainText().toStdString(), ChangeOrigin::Ui);
		}
	};
	auto flush_pending = [debounce, send_now]() {
		if (debounce->isActive()) {
			debounce->stop();
			send_now();
		}
	};

	if (flush_all) {
		QPointer<QPlainTextEdit> safe_edit(edit);
		flush_all->push_back([safe_edit, flush_pending]() {
			if (safe_edit) {
				flush_pending();
			}
		});
	}

	const std::optional<int> max_len = def.max_length;
	QObject::connect(debounce, &QTimer::timeout, edit, send_now);
	QObject::connect(edit, &QPlainTextEdit::textChanged, edit, [edit, debounce, max_len]() {
		if (max_len.has_value()) {
			const QString txt = edit->toPlainText();
			if (txt.size() > *max_len) {
				const QSignalBlocker blocker(edit);
				QTextCursor cursor = edit->textCursor();
				const int pos = std::min(cursor.position(), *max_len);
				edit->setPlainText(txt.left(*max_len));
				cursor.setPosition(pos);
				edit->setTextCursor(cursor);
			}
		}
		debounce->start();
	});

	auto *filter = new MultilineTextFilter(
		flush_pending,
		[submit_action, engine]() {
			if (submit_action.has_value() && !submit_action->empty()) {
				if (auto eng = engine.lock()) {
					eng->run_action(*submit_action, ChangeOrigin::Ui);
				}
			}
		},
		edit);
	edit->installEventFilter(filter);

	QWidget *cell = wrap_labeled_field(to_qstring(def.label), edit, section);
	section->add_control_widget(cell, true);

	if (prev_focusable) {
		QWidget::setTabOrder(prev_focusable, edit);
	}
	prev_focusable = edit;

	BoundControlWidget bound;
	bound.key = key;
	bound.type = ControlType::Text;
	bound.widget = edit;
	bound.flush_pending = flush_pending;
	bound.cancel_pending = [debounce]() {
		debounce->stop();
	};
	bound.apply_external_value = [edit, debounce](const PropertyValue &v) {
		if (const auto *s = std::get_if<std::string>(&v)) {
			debounce->stop();
			const QString qs = to_qstring(*s);
			if (edit->toPlainText() != qs) {
				const QSignalBlocker blocker(edit);
				edit->setPlainText(qs);
			}
		}
	};
	bindings.push_back(std::move(bound));
}

void build_number_control(const ControlDef &def, const std::optional<PropertyValue> &init_val,
			  std::weak_ptr<Engine> engine, CollapsibleSection *section,
			  std::vector<BoundControlWidget> &bindings, QWidget *&prev_focusable)
{
	const double min_v = def.min.value_or(-1e9);
	const double max_v = def.max.value_or(1e9);
	const double step_v = (def.step.has_value() && *def.step > 0.0) ? *def.step : 1.0;

	double initial_num = std::clamp(0.0, min_v, max_v);
	if (init_val.has_value()) {
		if (const auto *d = std::get_if<double>(&*init_val)) {
			initial_num = std::clamp(*d, min_v, max_v);
		}
	}

	auto *spin = new QDoubleSpinBox(section);
	spin->setRange(min_v, max_v);
	spin->setSingleStep(step_v);
	spin->setDecimals(decimals_from_step(step_v));
	if (!def.unit.empty()) {
		spin->setSuffix(QStringLiteral(" ") + to_qstring(def.unit));
	}
	if (!def.tooltip.empty()) {
		spin->setToolTip(to_qstring(def.tooltip));
	}
	spin->setValue(initial_num);

	const std::string key = def.key;
	QSlider *slider = nullptr;
	QWidget *field_widget = spin;

	if (def.slider && def.min.has_value() && def.max.has_value() && *def.max > *def.min) {
		auto *row = new QWidget(section);
		auto *h = new QHBoxLayout(row);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(6);

		const int slider_steps = std::clamp(static_cast<int>(std::llround((max_v - min_v) / step_v)), 1, 10000);
		slider = new QSlider(Qt::Horizontal, row);
		slider->setRange(0, slider_steps);
		if (!def.tooltip.empty()) {
			slider->setToolTip(to_qstring(def.tooltip));
		}

		auto value_to_tick = [min_v, max_v, slider_steps](double val) {
			const double t = (val - min_v) / (max_v - min_v);
			return std::clamp(static_cast<int>(std::llround(t * static_cast<double>(slider_steps))), 0,
					  slider_steps);
		};
		auto tick_to_value = [min_v, max_v, slider_steps](int tick) {
			const double t = static_cast<double>(tick) / static_cast<double>(slider_steps);
			return min_v + t * (max_v - min_v);
		};

		slider->setValue(value_to_tick(initial_num));

		QObject::connect(slider, &QSlider::valueChanged, row, [spin, tick_to_value, key, engine](int tick) {
			const double val = tick_to_value(tick);
			{
				const QSignalBlocker blocker(spin);
				spin->setValue(val);
			}
			if (auto eng = engine.lock()) {
				eng->set_control(key, val, ChangeOrigin::Ui);
			}
		});

		QObject::connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), row,
				 [slider, value_to_tick, key, engine](double val) {
					 {
						 const QSignalBlocker blocker(slider);
						 slider->setValue(value_to_tick(val));
					 }
					 if (auto eng = engine.lock()) {
						 eng->set_control(key, val, ChangeOrigin::Ui);
					 }
				 });

		h->addWidget(slider, 1);
		h->addWidget(spin, 0);
		field_widget = row;
	} else {
		QObject::connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), spin,
				 [key, engine](double val) {
					 if (auto eng = engine.lock()) {
						 eng->set_control(key, val, ChangeOrigin::Ui);
					 }
				 });
	}

	QWidget *cell = wrap_labeled_field(to_qstring(def.label), field_widget, section);
	section->add_control_widget(cell, def.full_row);

	if (slider) {
		if (prev_focusable) {
			QWidget::setTabOrder(prev_focusable, slider);
		}
		QWidget::setTabOrder(slider, spin);
		prev_focusable = spin;
	} else {
		if (prev_focusable) {
			QWidget::setTabOrder(prev_focusable, spin);
		}
		prev_focusable = spin;
	}

	BoundControlWidget bound;
	bound.key = key;
	bound.type = ControlType::Number;
	bound.widget = spin;
	bound.apply_external_value = [spin, slider, min_v, max_v](const PropertyValue &v) {
		if (const auto *d = std::get_if<double>(&v)) {
			const double clamped = std::clamp(*d, min_v, max_v);
			{
				const QSignalBlocker blocker(spin);
				spin->setValue(clamped);
			}
			if (slider && max_v > min_v) {
				const QSignalBlocker blocker(slider);
				const double t = (clamped - min_v) / (max_v - min_v);
				slider->setValue(
					static_cast<int>(std::llround(t * static_cast<double>(slider->maximum()))));
			}
		}
	};
	bindings.push_back(std::move(bound));
}

void build_toggle_control(const ControlDef &def, const std::optional<PropertyValue> &init_val,
			  std::weak_ptr<Engine> engine, CollapsibleSection *section,
			  std::vector<BoundControlWidget> &bindings, QWidget *&prev_focusable)
{
	bool checked = false;
	if (init_val.has_value()) {
		if (const auto *b = std::get_if<bool>(&*init_val)) {
			checked = *b;
		}
	}

	const QString text = def.label.empty() ? to_qstring(def.key) : to_qstring(def.label);
	auto *cb = new QCheckBox(text, section);
	cb->setChecked(checked);
	if (!def.tooltip.empty()) {
		cb->setToolTip(to_qstring(def.tooltip));
	}

	const std::string key = def.key;
	QObject::connect(cb, &QCheckBox::toggled, cb, [key, engine](bool val) {
		if (auto eng = engine.lock()) {
			eng->set_control(key, val, ChangeOrigin::Ui);
		}
	});

	section->add_control_widget(cb, def.full_row);
	if (prev_focusable) {
		QWidget::setTabOrder(prev_focusable, cb);
	}
	prev_focusable = cb;

	BoundControlWidget bound;
	bound.key = key;
	bound.type = ControlType::Toggle;
	bound.widget = cb;
	bound.apply_external_value = [cb](const PropertyValue &v) {
		if (const auto *b = std::get_if<bool>(&v)) {
			if (cb->isChecked() != *b) {
				const QSignalBlocker blocker(cb);
				cb->setChecked(*b);
			}
		}
	};
	bindings.push_back(std::move(bound));
}

void build_color_control(const ControlDef &def, const std::optional<PropertyValue> &init_val,
			 std::weak_ptr<Engine> engine, CollapsibleSection *section,
			 std::vector<BoundControlWidget> &bindings, QWidget *&prev_focusable)
{
	Color initial_color{255, 255, 255, 255};
	if (init_val.has_value()) {
		if (const auto *c = std::get_if<Color>(&*init_val)) {
			initial_color = *c;
		} else if (const auto *s = std::get_if<std::string>(&*init_val)) {
			auto parsed = parse_color(*s);
			if (parsed.is_ok()) {
				initial_color = parsed.value();
			}
		}
	}

	auto *btn = new QPushButton(section);
	if (!def.tooltip.empty()) {
		btn->setToolTip(to_qstring(def.tooltip));
	}

	auto current_color = std::make_shared<Color>(initial_color);
	update_color_button_visual(btn, *current_color);

	const std::string key = def.key;
	const QString dialog_title = def.label.empty() ? QStringLiteral("Select Color") : to_qstring(def.label);

	QObject::connect(btn, &QPushButton::clicked, btn, [btn, current_color, dialog_title, key, engine]() {
		const QColor picked = QColorDialog::getColor(naxtv_to_qcolor(*current_color), btn, dialog_title,
							     QColorDialog::ShowAlphaChannel);
		if (!picked.isValid()) {
			return;
		}
		*current_color = qcolor_to_naxtv(picked);
		update_color_button_visual(btn, *current_color);
		if (auto eng = engine.lock()) {
			eng->set_control(key, *current_color, ChangeOrigin::Ui);
		}
	});

	QWidget *cell = wrap_labeled_field(to_qstring(def.label), btn, section);
	section->add_control_widget(cell, def.full_row);

	if (prev_focusable) {
		QWidget::setTabOrder(prev_focusable, btn);
	}
	prev_focusable = btn;

	BoundControlWidget bound;
	bound.key = key;
	bound.type = ControlType::Color;
	bound.widget = btn;
	bound.apply_external_value = [btn, current_color](const PropertyValue &v) {
		Color c;
		if (const auto *col = std::get_if<Color>(&v)) {
			c = *col;
		} else if (const auto *s = std::get_if<std::string>(&v)) {
			auto parsed = parse_color(*s);
			if (parsed.is_err()) {
				return;
			}
			c = parsed.value();
		} else {
			return;
		}
		*current_color = c;
		update_color_button_visual(btn, c);
	};
	bindings.push_back(std::move(bound));
}

std::optional<PropertyValue> option_payload(const DropdownOptionDef &opt)
{
	if (opt.apply.has_value()) {
		return PropertyValue{*opt.apply};
	}
	if (opt.value.has_value()) {
		return *opt.value;
	}
	return std::nullopt;
}

void build_dropdown_control(const ControlDef &def, const std::optional<PropertyValue> &init_val,
			    std::weak_ptr<Engine> engine, CollapsibleSection *section,
			    std::vector<BoundControlWidget> &bindings, QWidget *&prev_focusable)
{
	auto *combo = new QComboBox(section);
	if (!def.tooltip.empty()) {
		combo->setToolTip(to_qstring(def.tooltip));
	}

	int matched_idx = -1;
	for (int i = 0; i < static_cast<int>(def.options.size()); ++i) {
		const auto &opt = def.options[static_cast<std::size_t>(i)];
		combo->addItem(to_qstring(opt.label), i);
		if (init_val.has_value() && matched_idx < 0) {
			auto payload = option_payload(opt);
			if (payload.has_value() && *payload == *init_val) {
				matched_idx = i;
			}
		}
	}
	if (matched_idx >= 0) {
		combo->setCurrentIndex(matched_idx);
	}

	const std::string key = def.key;
	const std::vector<DropdownOptionDef> options = def.options;
	QObject::connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), combo,
			 [combo, key, options, engine](int idx) {
				 const QVariant data = combo->itemData(idx);
				 if (!data.isValid()) {
					 return;
				 }
				 const int opt_idx = data.toInt();
				 if (opt_idx < 0 || opt_idx >= static_cast<int>(options.size())) {
					 return;
				 }
				 auto payload = option_payload(options[static_cast<std::size_t>(opt_idx)]);
				 if (payload.has_value()) {
					 if (auto eng = engine.lock()) {
						 eng->set_control(key, *payload, ChangeOrigin::Ui);
					 }
				 }
			 });

	QWidget *cell = wrap_labeled_field(to_qstring(def.label), combo, section);
	section->add_control_widget(cell, def.full_row);

	if (prev_focusable) {
		QWidget::setTabOrder(prev_focusable, combo);
	}
	prev_focusable = combo;

	BoundControlWidget bound;
	bound.key = key;
	bound.type = ControlType::Dropdown;
	bound.widget = combo;
	bound.apply_external_value = [combo, options](const PropertyValue &v) {
		for (int i = 0; i < static_cast<int>(options.size()); ++i) {
			auto payload = option_payload(options[static_cast<std::size_t>(i)]);
			if (payload.has_value() && *payload == v) {
				if (combo->currentIndex() != i) {
					const QSignalBlocker blocker(combo);
					combo->setCurrentIndex(i);
				}
				return;
			}
		}
	};
	bindings.push_back(std::move(bound));
}

void build_button_control(const ControlDef &def, std::weak_ptr<Engine> engine, CollapsibleSection *section,
			  const std::shared_ptr<std::vector<std::function<void()>>> &flush_all,
			  QWidget *&prev_focusable)
{
	const QString label = def.label.empty() ? to_qstring(def.action) : to_qstring(def.label);
	auto *btn = new QPushButton(label, section);
	if (!def.tooltip.empty()) {
		btn->setToolTip(to_qstring(def.tooltip));
	}

	if (def.style == ButtonStyle::Primary) {
		btn->setStyleSheet(
			QStringLiteral("QPushButton { background-color: #1f6feb; color: #ffffff; font-weight: 600; "
				       "padding: 6px 12px; border-radius: 4px; }"
				       "QPushButton:hover { background-color: #2f81f7; }"
				       "QPushButton:pressed { background-color: #1a5cd7; }"));
	} else if (def.style == ButtonStyle::Danger) {
		btn->setStyleSheet(
			QStringLiteral("QPushButton { background-color: #c93c37; color: #ffffff; font-weight: 600; "
				       "padding: 6px 12px; border-radius: 4px; }"
				       "QPushButton:hover { background-color: #df4d47; }"
				       "QPushButton:pressed { background-color: #a92d29; }"));
	}

	const std::string action = def.action;
	QObject::connect(btn, &QPushButton::clicked, btn, [action, engine, flush_all]() {
		if (flush_all) {
			for (const auto &fn : *flush_all) {
				if (fn) {
					fn();
				}
			}
		}
		if (auto eng = engine.lock()) {
			eng->run_action(action, ChangeOrigin::Ui);
		}
	});

	section->add_control_widget(btn, def.full_row);
	if (prev_focusable) {
		QWidget::setTabOrder(prev_focusable, btn);
	}
	prev_focusable = btn;
}

void build_label_control(const ControlDef &def, CollapsibleSection *section)
{
	auto *lbl = new QLabel(to_qstring(def.label), section);
	lbl->setWordWrap(true);
	if (!def.tooltip.empty()) {
		lbl->setToolTip(to_qstring(def.tooltip));
	}
	section->add_control_widget(lbl, true);
}

void build_separator_control(CollapsibleSection *section)
{
	auto *line = new QFrame(section);
	line->setFrameShape(QFrame::HLine);
	line->setFrameShadow(QFrame::Sunken);
	section->add_control_widget(line, true);
}

} // namespace

PanelBuildResult build_panel_ui(const PanelDef &panel, const ControlValueMap &initial_values,
				std::weak_ptr<Engine> engine, QWidget *parent,
				std::function<void(const std::string &)> on_warning)
{
	PanelBuildResult result;
	result.container = new QWidget(parent);

	auto *root_layout = new QVBoxLayout(result.container);
	root_layout->setContentsMargins(0, 0, 0, 0);
	root_layout->setSpacing(10);

	QWidget *prev_focusable = nullptr;
	auto flush_all = std::make_shared<std::vector<std::function<void()>>>();

	for (const auto &sec_def : panel.sections) {
		auto *section = new CollapsibleSection(to_qstring(sec_def.title), sec_def.columns, sec_def.collapsed,
						       result.container);
		result.sections.push_back(section);

		for (const auto &ctrl : sec_def.controls) {
			const auto init_val = resolve_initial_value(ctrl, initial_values);
			switch (ctrl.type) {
			case ControlType::Text:
				build_text_control(ctrl, init_val, engine, section, result.bindings, flush_all,
						   prev_focusable);
				break;
			case ControlType::Number:
				build_number_control(ctrl, init_val, engine, section, result.bindings, prev_focusable);
				break;
			case ControlType::Toggle:
				build_toggle_control(ctrl, init_val, engine, section, result.bindings, prev_focusable);
				break;
			case ControlType::Color:
				build_color_control(ctrl, init_val, engine, section, result.bindings, prev_focusable);
				break;
			case ControlType::Dropdown:
				build_dropdown_control(ctrl, init_val, engine, section, result.bindings,
						       prev_focusable);
				break;
			case ControlType::Button:
				build_button_control(ctrl, engine, section, flush_all, prev_focusable);
				break;
			case ControlType::Label:
				build_label_control(ctrl, section);
				break;
			case ControlType::Separator:
				build_separator_control(section);
				break;
			default: {
				auto *fallback = new QLabel(QStringLiteral("Unsupported control"), section);
				fallback->setEnabled(false);
				section->add_control_widget(fallback, true);
				if (on_warning) {
					on_warning("Unsupported control type in panel for key '" + ctrl.key + "'");
				}
				break;
			}
			}
		}

		root_layout->addWidget(section);
	}

	root_layout->addStretch(1);
	return result;
}

} // namespace naxtv::gc::ui

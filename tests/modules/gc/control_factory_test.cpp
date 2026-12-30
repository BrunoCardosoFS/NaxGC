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

#include <doctest/doctest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QThread>

#include "modules/gc/core/engine/engine.hpp"
#include "platform/ui/collapsible_section.hpp"
#include "modules/gc/ui/control_factory.hpp"

using namespace naxtv;
using namespace naxtv::gc;
using namespace naxtv::gc::ui;

namespace {

std::filesystem::path repo_template_dir()
{
	return std::filesystem::path(NAXTV_SOURCE_DIR) / "tests" / "modules" / "gc" / "fixtures" / "templates" / "classic_lower_third";
}

void process_events_for_ms(int ms)
{
	QElapsedTimer timer;
	timer.start();
	while (timer.elapsed() < ms) {
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
		QThread::msleep(5);
	}
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

const BoundControlWidget *find_binding(const std::vector<BoundControlWidget> &bindings, std::string_view key)
{
	for (const auto &b : bindings) {
		if (b.key == key) {
			return &b;
		}
	}
	return nullptr;
}

} // namespace

TEST_CASE("CollapsibleSection toggles collapsed state and builds multi-column grid")
{
	naxtv::ui::CollapsibleSection sec(QStringLiteral("Appearance"), 2, true);
	CHECK(sec.is_collapsed());
	CHECK(sec.columns() == 2);

	auto *w1 = new QLabel(QStringLiteral("A"));
	auto *w2 = new QLabel(QStringLiteral("B"));
	auto *w3 = new QLabel(QStringLiteral("Full"), &sec);
	sec.add_control_widget(w1, false);
	sec.add_control_widget(w2, false);
	sec.add_control_widget(w3, true);

	sec.set_collapsed(false);
	CHECK(!sec.is_collapsed());
	sec.set_collapsed(true);
	CHECK(sec.is_collapsed());
}

TEST_CASE("ControlFactory builds template/ panel and syncs without echo")
{
	auto engine = std::make_shared<Engine>();
	CHECK(engine->load_template(repo_template_dir()).is_ok());
	engine->wait_for_pending_loads();
	engine->tick(1.0f / 60.0f);

	const auto tpl = engine->active_template();
	const auto snap = engine->snapshot();
	REQUIRE(tpl != nullptr);
	REQUIRE(tpl->manifest.panel.has_value());
	REQUIRE(snap != nullptr);

	PanelBuildResult built = build_panel_ui(*tpl->manifest.panel, snap->controls, engine);
	std::unique_ptr<QWidget> root_guard(built.container);

	REQUIRE(built.sections.size() == 3);
	CHECK(!built.sections[0]->is_collapsed()); // Conteúdo
	CHECK(built.sections[1]->is_collapsed());  // Aparência
	CHECK(!built.sections[2]->is_collapsed()); // Exibição

	const auto *b_linha1 = find_binding(built.bindings, "linha1");
	const auto *b_tema = find_binding(built.bindings, "tema");
	const auto *b_cor = find_binding(built.bindings, "cor_borda");
	const auto *b_aovivo = find_binding(built.bindings, "aovivo");
	REQUIRE(b_linha1 != nullptr);
	REQUIRE(b_tema != nullptr);
	REQUIRE(b_cor != nullptr);
	REQUIRE(b_aovivo != nullptr);

	// Toggle widget -> Engine
	auto *cb = qobject_cast<QCheckBox *>(b_aovivo->widget);
	REQUIRE(cb != nullptr);
	CHECK(cb->isChecked() == true);
	cb->setChecked(false);
	engine->tick(1.0f / 60.0f);
	CHECK(std::get<bool>(engine->snapshot()->controls.at("aovivo")) == false);

	// Dropdown widget -> Engine (applies state)
	auto *combo = qobject_cast<QComboBox *>(b_tema->widget);
	REQUIRE(combo != nullptr);
	CHECK(combo->count() == 2);
	combo->setCurrentIndex(1); // Vermelho -> tema_vermelho
	engine->tick(1.0f / 60.0f);
	CHECK(std::get<std::string>(engine->snapshot()->controls.at("tema")) == "tema_vermelho");

	// External update via apply_external_value must NOT echo back to Engine
	CHECK(engine->set_control("tema", std::string("tema_azul"), ChangeOrigin::WebSocket).is_ok());
	engine->tick(1.0f / 60.0f);
	b_tema->apply_external_value(std::string("tema_azul"));
	CHECK(combo->currentIndex() == 0);

	// Text debounce (~75ms)
	auto *edit = qobject_cast<QLineEdit *>(b_linha1->widget);
	REQUIRE(edit != nullptr);
	edit->setText(QStringLiteral("Temp"));
	emit edit->textEdited(QStringLiteral("Temp"));
	// Immediately after textEdited, Engine still has old value
	engine->tick(1.0f / 60.0f);
	CHECK(std::get<std::string>(engine->snapshot()->controls.at("linha1")).empty());

	// Wait past 75ms debounce
	process_events_for_ms(110);
	engine->tick(1.0f / 60.0f);
	CHECK(std::get<std::string>(engine->snapshot()->controls.at("linha1")) == "Temp");

	// External color update
	auto *color_btn = qobject_cast<QPushButton *>(b_cor->widget);
	REQUIRE(color_btn != nullptr);
	b_cor->apply_external_value(Color{0x12, 0x34, 0x56, 0xff});
	CHECK(color_btn->property("naxtvColorHex").toString() == QStringLiteral("#123456"));
}

TEST_CASE("ControlFactory supports all 8 control types, submitAction, multiline, slider, and unknown fallback")
{
	auto engine = std::make_shared<Engine>();
	CHECK(engine->load_template(repo_template_dir()).is_ok());
	engine->wait_for_pending_loads();
	engine->tick(1.0f / 60.0f);

	PanelDef custom_panel;
	custom_panel.title = "All Controls";

	PanelSectionDef sec;
	sec.title = "Controls";
	sec.columns = 2;

	ControlDef c_text;
	c_text.type = ControlType::Text;
	c_text.key = "linha1";
	c_text.label = "Quick Line";
	c_text.submit_action = "show";
	sec.controls.push_back(c_text);

	ControlDef c_multi;
	c_multi.type = ControlType::Text;
	c_multi.key = "linha2";
	c_multi.label = "Bio";
	c_multi.multiline = true;
	c_multi.max_length = 10;
	sec.controls.push_back(c_multi);

	ControlDef c_num;
	c_num.type = ControlType::Number;
	c_num.key = "num_k";
	c_num.label = "Offset";
	c_num.min = 0.0;
	c_num.max = 100.0;
	c_num.step = 0.5;
	c_num.slider = true;
	c_num.unit = "px";
	c_num.default_value = 25.0;
	sec.controls.push_back(c_num);

	ControlDef c_lbl;
	c_lbl.type = ControlType::Label;
	c_lbl.label = "Static note";
	sec.controls.push_back(c_lbl);

	ControlDef c_sep;
	c_sep.type = ControlType::Separator;
	sec.controls.push_back(c_sep);

	ControlDef c_btn;
	c_btn.type = ControlType::Button;
	c_btn.label = "Run Show";
	c_btn.action = "show";
	c_btn.style = ButtonStyle::Danger;
	sec.controls.push_back(c_btn);

	ControlDef c_unknown;
	c_unknown.type = static_cast<ControlType>(99);
	c_unknown.key = "future_ctrl";
	sec.controls.push_back(c_unknown);

	custom_panel.sections.push_back(sec);

	std::vector<std::string> warnings;
	PanelBuildResult built = build_panel_ui(custom_panel, {}, engine, nullptr,
						[&warnings](const std::string &w) { warnings.push_back(w); });
	std::unique_ptr<QWidget> root_guard(built.container);

	CHECK(warnings.size() == 1);

	// Enter on submitAction text control flushes immediately and runs action
	const auto *b_text = find_binding(built.bindings, "linha1");
	REQUIRE(b_text != nullptr);
	auto *line_edit = qobject_cast<QLineEdit *>(b_text->widget);
	REQUIRE(line_edit != nullptr);
	line_edit->setText(QStringLiteral("Instant Enter"));
	emit line_edit->textEdited(QStringLiteral("Instant Enter"));
	emit line_edit->returnPressed();
	engine->tick(1.0f / 60.0f);

	CHECK(std::get<std::string>(engine->snapshot()->controls.at("linha1")) == "Instant Enter");
	CHECK(!engine->snapshot()->active_clips.empty());

	// Multiline maxLength truncation check
	const auto *b_multi = find_binding(built.bindings, "linha2");
	REQUIRE(b_multi != nullptr);
	auto *plain = qobject_cast<QPlainTextEdit *>(b_multi->widget);
	REQUIRE(plain != nullptr);
	plain->setPlainText(QStringLiteral("1234567890ABCDEF"));
	CHECK(plain->toPlainText() == QStringLiteral("1234567890"));

	// Number spinbox + slider + unit check
	const auto *b_num = find_binding(built.bindings, "num_k");
	REQUIRE(b_num != nullptr);
	auto *spin = qobject_cast<QDoubleSpinBox *>(b_num->widget);
	REQUIRE(spin != nullptr);
	CHECK(spin->value() == doctest::Approx(25.0));
	CHECK(spin->suffix() == QStringLiteral(" px"));
	b_num->apply_external_value(80.0);
	CHECK(spin->value() == doctest::Approx(80.0));

	// Destroying Engine while widgets still exist must remain safe (weak_ptr guard)
	engine.reset();
	line_edit->setText(QStringLiteral("After Destroy"));
	emit line_edit->textEdited(QStringLiteral("After Destroy"));
	process_events_for_ms(100);
	spin->setValue(50.0);
}

TEST_CASE("ControlFactory widgets stay synchronized with WebSocket updates without echo")
{
	struct RelaySink final : public EventSink {
		std::vector<BoundControlWidget> *bindings{nullptr};
		std::vector<StateChangedEvent> received;

		void on_engine_event(const EngineEvent &event) override
		{
			if (const auto *sc = std::get_if<StateChangedEvent>(&event)) {
				received.push_back(*sc);
				if (bindings && !sc->key.empty()) {
					for (const auto &b : *bindings) {
						if (b.key == sc->key && b.apply_external_value) {
							b.apply_external_value(sc->value);
						}
					}
				}
			}
		}
	};

	auto engine = std::make_shared<Engine>();
	REQUIRE(engine->load_template(repo_template_dir()).is_ok());
	engine->wait_for_pending_loads();
	engine->tick(1.0f / 60.0f);

	const auto tpl = engine->active_template();
	REQUIRE(tpl != nullptr);
	REQUIRE(tpl->manifest.panel.has_value());

	PanelBuildResult built =
		build_panel_ui(*tpl->manifest.panel, engine->snapshot()->controls, engine, nullptr, nullptr);
	std::unique_ptr<QWidget> root_guard(built.container);

	RelaySink sink;
	sink.bindings = &built.bindings;
	engine->subscribe(&sink);

	// 1. WebSocket set_control (text, toggle, color)
	REQUIRE(engine->set_control("linha1", std::string("WS Title"), ChangeOrigin::WebSocket).is_ok());
	REQUIRE(engine->set_control("aovivo", false, ChangeOrigin::WebSocket).is_ok());
	REQUIRE(engine->set_control("cor_borda", std::string("#224466"), ChangeOrigin::WebSocket).is_ok());
	// 2. WebSocket set_property (reverse sync to text control)
	REQUIRE(engine->set_property("layers.linha2texto.text", std::string("WS Subtitle"), ChangeOrigin::WebSocket)
			.is_ok());
	// 3. WebSocket apply_state (reverse sync to dropdown)
	REQUIRE(engine->apply_state("tema_vermelho", ChangeOrigin::WebSocket).is_ok());

	engine->tick(1.0f / 60.0f);
	process_events_for_ms(20);

	auto *edit1 = qobject_cast<QLineEdit *>(find_binding(built.bindings, "linha1")->widget);
	auto *edit2 = qobject_cast<QLineEdit *>(find_binding(built.bindings, "linha2")->widget);
	auto *toggle = qobject_cast<QCheckBox *>(find_binding(built.bindings, "aovivo")->widget);
	auto *color_btn = qobject_cast<QPushButton *>(find_binding(built.bindings, "cor_borda")->widget);
	auto *combo = qobject_cast<QComboBox *>(find_binding(built.bindings, "tema")->widget);
	REQUIRE(edit1 != nullptr);
	REQUIRE(edit2 != nullptr);
	REQUIRE(toggle != nullptr);
	REQUIRE(color_btn != nullptr);
	REQUIRE(combo != nullptr);

	CHECK(edit1->text() == QStringLiteral("WS Title"));
	CHECK(edit2->text() == QStringLiteral("WS Subtitle"));
	CHECK(toggle->isChecked() == false);
	CHECK(color_btn->property("naxtvColorHex").toString() == QStringLiteral("#224466"));
	CHECK(combo->currentText() == QStringLiteral("Vermelho"));

	// Ensure apply_external_value blocked signals and did NOT echo ChangeOrigin::Ui commands back to Engine
	sink.received.clear();
	engine->tick(1.0f / 60.0f);
	CHECK(sink.received.empty());

	engine->unsubscribe(&sink);
}

TEST_CASE("ControlFactory builds default broadcast multi-slot panel and flushes buffered text on button click")
{
	const std::filesystem::path tpl_dir = std::filesystem::path(NAXTV_SOURCE_DIR) / "templates" / "gc" / "default";
	auto engine = std::make_shared<Engine>();
	REQUIRE(engine->load_template(tpl_dir).is_ok());
	engine->wait_for_pending_loads();
	engine->tick(1.0f / 60.0f);

	const auto tpl = engine->active_template();
	const auto snap = engine->snapshot();
	REQUIRE(tpl != nullptr);
	REQUIRE(tpl->manifest.panel.has_value());
	REQUIRE(snap != nullptr);

	PanelBuildResult built = build_panel_ui(*tpl->manifest.panel, snap->controls, engine);
	std::unique_ptr<QWidget> root_guard(built.container);

	REQUIRE(built.sections.size() == 6);
	CHECK(built.sections[1]->columns() == 2); // GC: Exibição

	auto find_slot_buttons = [&](std::size_t section_idx) -> std::pair<QPushButton *, QPushButton *> {
		QPushButton *enter_btn = nullptr;
		QPushButton *exit_btn = nullptr;
		for (QPushButton *btn : built.sections[section_idx]->findChildren<QPushButton *>()) {
			if (btn->text() == QStringLiteral("Entrar Texto")) {
				enter_btn = btn;
			} else if (btn->text() == QStringLiteral("Fechar Texto")) {
				exit_btn = btn;
			}
		}
		return {enter_btn, exit_btn};
	};

	for (std::size_t slot = 1; slot <= 3; ++slot) {
		const std::size_t sec_idx = slot + 1;
		CHECK(built.sections[sec_idx]->columns() == 2);
		const std::string k1 = "gc" + std::to_string(slot) + "_linha1";
		const std::string k2 = "gc" + std::to_string(slot) + "_linha2";
		REQUIRE(find_binding(built.bindings, k1) != nullptr);
		REQUIRE(find_binding(built.bindings, k2) != nullptr);
		auto [enter_btn, exit_btn] = find_slot_buttons(sec_idx);
		REQUIRE(enter_btn != nullptr);
		REQUIRE(exit_btn != nullptr);
	}

	auto *edit1 = qobject_cast<QLineEdit *>(find_binding(built.bindings, "gc1_linha1")->widget);
	auto *edit2 = qobject_cast<QLineEdit *>(find_binding(built.bindings, "gc2_linha1")->widget);
	REQUIRE(edit1 != nullptr);
	REQUIRE(edit2 != nullptr);

	auto [enter_btn1, exit_btn1] = find_slot_buttons(2);
	auto [enter_btn2, exit_btn2] = find_slot_buttons(3);
	REQUIRE(enter_btn1 != nullptr);
	REQUIRE(exit_btn1 != nullptr);
	REQUIRE(enter_btn2 != nullptr);
	REQUIRE(exit_btn2 != nullptr);

	// Simulate typing immediately followed by clicking Slot 1 "Entrar Texto" before the 75ms debounce expires
	edit1->setText(QStringLiteral("Urgente"));
	emit edit1->textEdited(QStringLiteral("Urgente"));
	enter_btn1->click();

	// Advance enough ticks for gc.logo.in + gc.open_text_sequence commit
	for (int i = 0; i < 40; ++i) {
		engine->tick(1.0f / 60.0f);
	}

	auto on_air = engine->scene().get_property_effective("layers.gc_linha1.text");
	REQUIRE(on_air.is_ok());
	CHECK(std::get<std::string>(on_air.value()) == "Urgente");

	// Typing in Slot 2 and clicking Slot 2 "Entrar Texto" swaps on-air text to Slot 2
	edit2->setText(QStringLiteral("Segundo Bloco"));
	emit edit2->textEdited(QStringLiteral("Segundo Bloco"));
	enter_btn2->click();

	for (int i = 0; i < 70; ++i) {
		engine->tick(1.0f / 60.0f);
	}

	on_air = engine->scene().get_property_effective("layers.gc_linha1.text");
	REQUIRE(on_air.is_ok());
	CHECK(std::get<std::string>(on_air.value()) == "Segundo Bloco");
	CHECK(edit1->text() == QStringLiteral("Urgente"));
}

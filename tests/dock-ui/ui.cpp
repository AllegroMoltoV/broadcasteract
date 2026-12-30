// SPDX-License-Identifier: GPL-2.0-or-later
#include "obs-module.h"
#include "obs-frontend-api.h"
#include "../../src/dock.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSlider>
#include <cstdio>
#include <cstdlib>

static Source a{"First"}, b{"Second"};
static QDockWidget *dock;

Source *obs_get_source_by_uuid(const char *uuid)
{
	return !std::strcmp(uuid, "a") ? &a : !std::strcmp(uuid, "b") ? &b : nullptr;
}

void *obs_frontend_get_main_window() { return dock; }

bool obs_frontend_add_dock_by_id(const char *id, const char *, void *widget)
{
	dock->setObjectName(id);
	dock->setWidget(static_cast<QWidget *>(widget));
	return true;
}

#define CHECK(test)                                                                                                    \
	do {                                                                                                           \
		if (!(test)) {                                                                                         \
			std::fprintf(stderr, "line %d failed: %s\n", __LINE__, #test);                                 \
			std::exit(1);                                                                                  \
		}                                                                                                      \
	} while (0)

template <class Condition> void waitFor(Condition ready)
{
	QElapsedTimer elapsed;
	elapsed.start();
	while (!ready() && elapsed.elapsed() < 2000)
		QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
}

#define WAIT(test)                                                                                                     \
	do {                                                                                                           \
		waitFor([&] { return (test); });                                                                       \
		CHECK(test);                                                                                           \
	} while (0)

static void expect(act::DockPort &port, const char *id, double value)
{
	auto action = port.take();
	CHECK(!std::strcmp(action.id, id));
	CHECK(action.value == value);
	CHECK(!port.take().id[0]);
	act::Panel page{};
	port.snapshot(page);
	port.publish(page);
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	QDockWidget container;
	dock = &container;
	act::installDock();
	auto selector = dock->findChild<QComboBox *>();
	CHECK(selector);
	auto button = [] { return dock->findChild<QPushButton *>("act-go"); };
	using Kind = act::ControlType;
	act::Panel page{3,
			{{Kind::Button, "Go", {"go", 0}},
			 {Kind::Slider, "Level", {"level", .5}},
			 {Kind::Checkbox, "Sound", {"sound", 0}}}};
	auto first = act::connectDock("a");
	first->status = 1;
	WAIT(dock->isVisible() && selector->count() == 1);
	auto start = dock->findChild<QPushButton *>("common-start");
	CHECK(start && start->isEnabled());
	auto status = dock->findChild<QLabel *>("common-status");
	CHECK(status && status->text() == "Ready");
	first->audioUnassigned = true;
	first->status = 4;
	WAIT(status->text() == "MissingBoth");
	first->status = 1;
	WAIT(status->text() == "Ready\nMissingAudio");
	CHECK(start->isEnabled());
	selector->setFocus();
	QKeyEvent tab(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
	QApplication::sendEvent(selector, &tab);
	CHECK(dock->focusWidget() == start);
	QKeyEvent down(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
	QKeyEvent up(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
	QApplication::sendEvent(start, &down);
	QApplication::sendEvent(start, &up);
	CHECK(first->command.exchange(act::DockPort::Command::None) == act::DockPort::Command::Start);
	first->status = 2;
	first->publish(page);
	WAIT(dock->isVisible() && button() && button()->isVisible());
	CHECK(selector->currentData().toString() == "a");
	CHECK(status->text() == "Playing\nMissingAudio");
	auto second = act::connectDock("b");
	second->publish(page);
	a.name = "Renamed";
	WAIT(selector->count() == 2 && selector->currentText() == "Renamed");
	auto bgm = dock->findChild<QSlider *>("common-bgm");
	auto se = dock->findChild<QSlider *>("common-se");
	CHECK(bgm && se && bgm->value() == 100 && se->value() == 100);
	CHECK(dock->findChildren<QSlider *>().size() == 3); // plus the game's own slider
	bgm->setValue(0);
	se->setSliderDown(true);
	se->setValue(35);
	CHECK(first->bgmPercent == 0 && first->sePercent == 35);
	selector->setCurrentIndex(selector->findData("b"));
	CHECK(bgm->value() == 100 && se->value() == 100);
	WAIT(status->text() == "Choose");
	se->setValue(64);
	se->setSliderDown(false);
	CHECK(second->sePercent == 100 && first->sePercent == 35);
	bgm->setValue(80);
	selector->setCurrentIndex(selector->findData("a"));
	CHECK(second->bgmPercent == 80 && bgm->value() == 0 && se->value() == 35);
	CHECK(!first->take().id[0] && !second->take().id[0]);
	button()->click();
	button()->click();
	auto slider = dock->findChild<QSlider *>("act-level");
	CHECK(slider && slider->value() == 50);
	slider->setValue(60);
	expect(*first, "go", 1);
	CHECK(!second->take().id[0]);
	slider->setValue(61);
	slider->setValue(62);
	expect(*first, "level", .62);
	auto check = dock->findChild<QCheckBox *>();
	CHECK(check);
	check->click();
	check->click();
	expect(*first, "sound", 0);

	auto reload = dock->findChild<QPushButton *>("common-reload");
	auto stop = dock->findChild<QPushButton *>("common-stop");
	second->status = 2;
	CHECK(reload && stop && reload->isEnabled());
	QApplication::sendEvent(reload, &down);
	selector->setCurrentIndex(selector->findData("b"));
	QApplication::sendEvent(reload, &up);
	using Command = act::DockPort::Command;
	CHECK(first->command == Command::None && second->command == Command::None);
	reload->click();
	CHECK(second->command == Command::Reload);
	stop->click();
	CHECK(second->command.exchange(Command::None) == Command::Stop);
	CHECK(first->command == Command::None);
	selector->setCurrentIndex(selector->findData("a"));

	// Both sources declare the same IDs and revisions.
	selector->setCurrentIndex(selector->findData("b"));
	CHECK(button());
	QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
	QKeyEvent release(QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier);
	QApplication::sendEvent(button(), &press);
	QApplication::sendEvent(button(), &release);
	expect(*second, "go", 1);
	CHECK(!first->take().id[0]);

	// Invalidate both a queued click and a stale widget before the next Qt tick.
	button()->click();
	page.items[0] = {Kind::Button, "Retry", {"go", 0}};
	second->publish(page);
	button()->click();
	CHECK(!second->take().id[0]);
	WAIT(button() && button()->text() == "Retry");
	button()->click();
	expect(*second, "go", 1);

	// Stop and restart between refreshes. The old widget cannot target the new port.
	QPointer<QPushButton> old = button();
	second.reset();
	second = act::connectDock("b");
	second->publish(page);
	old->click();
	CHECK(!second->take().id[0] && !first->take().id[0]);
	WAIT(!old && button());
	button()->click();
	expect(*second, "go", 1);

	// Stop across a refresh. The other source must not become the implicit target.
	second.reset();
	button()->click();
	WAIT(selector->count() == 1 && selector->currentIndex() == -1 && !button());
	CHECK(!bgm->isEnabled() && !se->isEnabled());
	CHECK(!first->take().id[0]);
	second = act::connectDock("b");
	second->publish(page);
	WAIT(selector->count() == 2);
	CHECK(!button());
	selector->setCurrentIndex(selector->findData("b"));
	CHECK(button());
	button()->click();
	expect(*second, "go", 1);
	CHECK(!first->take().id[0]);
	second->publish({});
	WAIT(!button());
	return 0;
}

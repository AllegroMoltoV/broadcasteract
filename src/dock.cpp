// SPDX-License-Identifier: GPL-2.0-or-later
#define NOMINMAX
#include "dock.hpp"
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>
#include <map>
#include <string>

namespace act
{
namespace
{
using Ports = std::map<std::string, std::weak_ptr<DockPort>>;
Ports sources;
std::mutex sourceLock;

QLabel *makeLabel()
{
	auto label = new QLabel;
	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);
	return label;
}

class Controls final : public QWidget
{
	QComboBox *selector = new QComboBox;
	QScrollArea *scroll = new QScrollArea;
	QLabel *placeholder = makeLabel();
	QPushButton *start = new QPushButton(obs_module_text("Start"));
	QPushButton *stop = new QPushButton(obs_module_text("Stop"));
	QPushButton *reload = new QPushButton(obs_module_text("Reload"));
	QSlider *bgm = new QSlider(Qt::Horizontal);
	QSlider *se = new QSlider(Qt::Horizontal);
	bool hadSources = false;
	bool showing = false;
	std::weak_ptr<DockPort> bound;
	uint64_t revision = 0;
	bool first = true;
	Ports available;
	std::weak_ptr<DockPort> pressedTarget;
	std::weak_ptr<DockPort> bgmTarget, seTarget;
	QPushButton *pressedButton = nullptr;
	struct Row {
		QLabel *label = nullptr;
		QProgressBar *meter = nullptr;
		QSlider *slider = nullptr;
		QCheckBox *check = nullptr;
	};
	Row rows[Panel::capacity]{};

	void refreshSources()
	{
		Ports live;
		{
			std::lock_guard guard(sourceLock);
			for (auto it = sources.begin(); it != sources.end();) {
				if (it->second.expired())
					it = sources.erase(it);
				else
					++it;
			}
			live = sources;
		}
		auto current = selector->currentData().toString();
		const QSignalBlocker block(selector);
		for (int i = selector->count() - 1; i >= 0; --i)
			if (!live.count(selector->itemData(i).toString().toStdString()))
				selector->removeItem(i);
		for (auto &[id, port] : live) {
			auto s = obs_get_source_by_uuid(id.c_str());
			if (!s || obs_source_removed(s)) {
				if (s)
					obs_source_release(s);
				int index = selector->findData(QString::fromStdString(id));
				if (index >= 0)
					selector->removeItem(index);
				continue;
			}
			auto title = QString::fromUtf8(obs_source_get_name(s));
			obs_source_release(s);
			auto key = QString::fromStdString(id);
			int index = selector->findData(key);
			if (index < 0)
				selector->addItem(title, key);
			else if (selector->itemText(index) != title)
				selector->setItemText(index, title);
		}
		if (selector->count() == 1 && !hadSources)
			selector->setCurrentIndex(0);
		else if (current.isEmpty() || selector->currentData().toString() != current)
			selector->setCurrentIndex(-1);
		hadSources |= selector->count() > 0;
		available = std::move(live);
	}

	void rebuild(const Panel &panel)
	{
		auto body = new QWidget;
		auto layout = new QVBoxLayout(body);
		layout->setContentsMargins(4, 4, 4, 4);
		for (unsigned i = 0; i < panel.count; ++i) {
			auto &item = panel.items[i];
			auto text = QString::fromUtf8(item.label);
			auto send = [target = bound, page = revision, i](double value) {
				if (auto port = target.lock())
					port->send(page, i, value);
			};
			auto &row = rows[i];
			row = {};
			if (item.type == ControlType::Text || item.type == ControlType::Slider ||
			    item.type == ControlType::Meter) {
				row.label = makeLabel();
				layout->addWidget(row.label);
			}
			auto caption = text;
			caption.replace("&", "&&");
			QWidget *control = nullptr;
			if (item.type == ControlType::Meter) {
				control = row.meter = new QProgressBar;
				row.meter->setRange(0, 100);
			} else if (item.type == ControlType::Slider) {
				control = row.slider = new QSlider(Qt::Horizontal);
				row.slider->setRange(0, 100);
				row.slider->setTracking(false);
				connect(row.slider, &QSlider::valueChanged, this, [send](int n) { send(n / 100.); });
			} else if (item.type == ControlType::Checkbox) {
				control = row.check = new QCheckBox(caption);
				connect(row.check, &QCheckBox::clicked, this,
					[send](bool checked) { send(checked ? 1 : 0); });
			} else if (item.type == ControlType::Button) {
				auto btn = new QPushButton(caption);
				control = btn;
				connect(btn, &QPushButton::clicked, this, [send] { send(1); });
			}
			if (control) {
				control->setAccessibleName(text);
				control->setObjectName("act-" + QString::fromUtf8(item.field.id));
				control->setMinimumWidth(0);
				control->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				layout->addWidget(control);
			}
		}
		layout->addStretch();
		scroll->setWidget(body);
	}

	void refresh()
	{
		auto it = available.find(selector->currentData().toString().toStdString());
		auto port = it != available.end() ? it->second.lock() : nullptr;
		Panel panel{};
		auto page = port ? port->snapshot(panel) : 0;
		if (port != bound.lock() || page != revision) {
			bound = port;
			revision = page;
			rebuild(panel);
		}
		auto src = port ? obs_get_source_by_uuid(selector->currentData().toByteArray().constData()) : nullptr;
		const bool selected = src && !obs_source_removed(src);
		showing = selected && obs_source_showing(src);
		auto sync = [selected](QSlider *slider, int value) {
			const QSignalBlocker block(slider);
			slider->setEnabled(selected);
			slider->setValue(value);
		};
		sync(bgm, selected ? port->bgmPercent.load() : 100);
		sync(se, selected ? port->sePercent.load() : 100);
		if (src)
			obs_source_release(src);
		auto state = port ? port->status.load() : 6;
		const char *keys[] = {"Stopped", "Ready",   "Playing", "RuntimeError",
				      "Missing", "Loading", "Choose",  "WrongExtension"};
		bool busy = port && port->command != DockPort::Command::None;
		start->setEnabled(showing && !busy && state != 2 && state != 5 && state != 6);
		stop->setEnabled(port && (state == 2 || state == 5 || busy));
		reload->setEnabled(port && !busy && state != 5 && state != 6);
		QString label = obs_module_text(!port		   ? "DockEmpty"
						: busy		   ? "DockWait"
						: port->loadFailed ? "LoadError"
						: state < 8	   ? keys[state]
								   : "LoadError");
		if (port && !showing)
			label += "\n" + QString::fromUtf8(obs_module_text("DockHidden"));
		if (port && port->waiting())
			label += "\n" + QString::fromUtf8(obs_module_text("DockWait"));
		if (port && port->savingFailed)
			label += "\n" + QString::fromUtf8(obs_module_text("SaveFailed"));
		if (port)
			label += QString::fromStdString(port->warning());
		placeholder->setText(label);
		scroll->setVisible(panel.count > 0);
		selector->setVisible(selector->count() > 0);
		for (unsigned i = 0; i < panel.count; ++i) {
			const auto &item = panel.items[i];
			auto &row = rows[i];
			if (row.label)
				row.label->setText(QString::fromUtf8(item.label));
			int percent = int(100 * item.field.value + 0.5);
			if (row.meter)
				row.meter->setValue(percent);
			if (row.slider && !row.slider->isSliderDown()) {
				const QSignalBlocker block(row.slider);
				row.slider->setValue(percent);
			}
			if (row.check)
				row.check->setChecked(item.field.value != 0);
		}
		if (first && selector->count()) {
			first = false;
			if (auto dock = qobject_cast<QDockWidget *>(parentWidget())) {
				dock->show();
				blog(LOG_INFO, "Broadcasteract dock opened");
				dock->raise();
			}
		}
	}

      public:
	Controls()
	{
		auto layout = new QVBoxLayout(this);
		selector->setAccessibleName(QString::fromUtf8(obs_module_text("DockSource")));
		selector->setPlaceholderText(selector->accessibleName());
		selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		placeholder->setText(QString::fromUtf8(obs_module_text("DockEmpty")));
		scroll->setWidgetResizable(true);
		layout->addWidget(selector);
		layout->addWidget(placeholder);
		auto add = [&](QPushButton *button, DockPort::Command action, const char *name) {
			layout->addWidget(button);
			button->setObjectName(name);
			connect(button, &QPushButton::pressed, this, [this, button] {
				pressedButton = button;
				pressedTarget = bound;
			});
			connect(button, &QPushButton::clicked, this, [this, action, button] {
				auto target = pressedTarget.lock();
				if (!target || pressedButton != button || target != bound.lock())
					return;
				pressedButton = nullptr;
				auto src = obs_get_source_by_uuid(selector->currentData().toByteArray().constData());
				if (src && !obs_source_removed(src) &&
				    (action != DockPort::Command::Start || obs_source_showing(src)))
					target->request(action);
				if (src)
					obs_source_release(src);
				refresh();
			});
		};
		add(start, DockPort::Command::Start, "common-start");
		add(stop, DockPort::Command::Stop, "common-stop");
		add(reload, DockPort::Command::Reload, "common-reload");
		auto volume = [this, layout](QSlider *slider, const char *key, const char *name,
		                             std::atomic<int> DockPort::*field) {
			auto label = new QLabel(QString::fromUtf8(obs_module_text(key)));
			label->setBuddy(slider);
			slider->setAccessibleName(label->text());
			slider->setObjectName(name);
			slider->setRange(0, 100);
			auto row = new QHBoxLayout;
			row->addWidget(label);
			row->addWidget(slider);
			layout->addLayout(row);
			connect(slider, &QSlider::sliderPressed, this, [this, slider] {
				(slider == bgm ? bgmTarget : seTarget) = bound;
			});
			connect(slider, &QSlider::valueChanged, this, [this, slider, field](int value) {
				auto target = bound.lock();
				if (!target || (slider->isSliderDown() &&
				    (slider == bgm ? bgmTarget : seTarget).lock() != target))
					return;
				auto src = obs_get_source_by_uuid(selector->currentData().toByteArray().constData());
				if (!src) return;
				if (!obs_source_removed(src)) {
					(target.get()->*field).store(value);
					if (!slider->isSliderDown()) obs_frontend_save();
				}
				obs_source_release(src);
			});
			connect(slider, &QSlider::sliderReleased, this, [] { obs_frontend_save(); });
		};
		volume(bgm, "BgmVolume", "common-bgm", &DockPort::bgmPercent);
		volume(se, "SeVolume", "common-se", &DockPort::sePercent);
		layout->addWidget(scroll);
		connect(selector, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
		auto timer = new QTimer(this);
		connect(timer, &QTimer::timeout, this, [this] {
			refreshSources();
			refresh();
		});
		timer->start(66);
		refresh();
	}
};

#ifdef ACT_PROBE
// Lua timers need not run on the Qt thread. Queue the same button click a user sees.
void click(void *, calldata_t *params)
{
	auto raw = calldata_string(params, "id");
	if (!raw || !*raw || !qApp)
		return;
	auto id = "act-" + QString::fromUtf8(raw);
	QMetaObject::invokeMethod(
	    qApp,
	    [id] {
		    auto main = static_cast<QWidget *>(obs_frontend_get_main_window());
		    auto dock = main ? main->findChild<QDockWidget *>("broadcasteract-controls") : nullptr;
		    auto btn = dock ? dock->findChild<QPushButton *>(id) : nullptr;
		    if (btn && btn->isVisible() && btn->isEnabled()) {
			    btn->click();
			    blog(LOG_INFO, "Broadcasteract probe dock click");
		    } else
			    blog(LOG_WARNING, "Broadcasteract probe dock missing button");
	    },
	    Qt::QueuedConnection);
	calldata_set_bool(params, "clicked", true);
}
#endif
} // namespace

std::shared_ptr<DockPort> connectDock(const char *uuid)
{
	auto result = std::make_shared<DockPort>();
	if (uuid && *uuid) {
		std::lock_guard guard(sourceLock);
		sources[uuid] = result;
	}
	return result;
}

void installDock()
{
	if (!qApp || !obs_frontend_get_main_window())
		return;
	auto widget = new Controls;
	if (!obs_frontend_add_dock_by_id("broadcasteract-controls", "Broadcasteract", widget)) {
		delete widget;
		blog(LOG_WARNING, "Broadcasteract dock unavailable");
		return;
	}
#ifdef ACT_PROBE
	proc_handler_add(obs_get_proc_handler(), "void broadcasteract_dock_click(string id, out bool clicked)", click,
			 nullptr);
#endif
}
} // namespace act

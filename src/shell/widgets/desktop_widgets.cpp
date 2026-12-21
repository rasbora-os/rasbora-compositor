// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/desktop_widgets.h"

#include <algorithm>
#include <cmath>

#include "base/dbus.h"
#include "base/i18n.h"
#include "base/logging.h"
#include "base/region.h"
#include "base/settings.h"
#include "input/seat.h"
#include "shell/common/app_launcher.h"
#include "shell/common/applications.h"
#include "shell/shell_data.h"
#include "shell/shell_window.h"
#include "shell/widgets/system_stats.h"
#include "shell/widgets/widget_batteries.h"
#include "shell/widgets/widget_dates.h"
#include "shell/widgets/widget_frame.h"
#include "shell/widgets/widget_gallery.h"
#include "shell/widgets/widget_layout.h"
#include "ui/embedded_window.h"
#include "ui/menu.h"
#include "ui/theme.h"
#include "ui/window.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

static const base::LogCategory cfWidgets("cutefish.shell.widgets");

static constexpr const char *kService = "org.cutefish.Widgets";
static constexpr auto kClockTick = std::chrono::seconds(1);
// Without a second hand to move, the date only has to turn over.
static constexpr auto kSlowTick = std::chrono::seconds(30);
static constexpr auto kStatsTick = std::chrono::seconds(2);
static constexpr auto kPhotoTick = std::chrono::minutes(15);
static constexpr const char *kPhotoFolderKey = "Photos/Folder";
// Between the gallery and the bottom of the work area.
static constexpr int kGalleryMargin = 24;

struct DesktopWidgets::Item {
    int id = 0;
    WidgetKind kind = WidgetKind::Clock;
    WidgetSize size = WidgetSize::Small;
    std::unique_ptr<ShellWindow> window;
    WidgetFrame *frame = nullptr;
    int glassDark = -1;
};

static render::GlassParams widgetGlass(bool dark)
{
    return dark ? popupGlass(0.12, 0.12, 0.13, 0.55) : popupGlass(0.97, 0.97, 0.98, 0.55);
}

DesktopWidgets::DesktopWidgets(Shell *shell, std::string layoutPath, Sources sources)
    : m_shell(shell)
    , m_layout(std::make_unique<WidgetLayout>(std::move(layoutPath)))
    , m_batteries(std::move(sources.batteries))
    , m_stats(std::move(sources.stats))
    , m_photos(std::move(sources.photos))
    , m_folderChooser(std::move(sources.folderChooser))
    , m_settingsPath(m_layout->path())
    , m_clock(sources.clock ? std::move(sources.clock) : [] { return std::chrono::system_clock::now(); })
{
    m_data.now = m_clock();
    m_data.batteries = m_batteries.get();
    m_data.stats = m_stats.get();
    m_data.photos = m_photos.get();
    if (m_stats)
        m_stats->update(std::chrono::steady_clock::now());
    m_lastMinute = localWallTime(m_data.now).minute;

    if (m_batteries) {
        m_subscriptions.push_back(m_batteries->changed.connect([this] {
            refresh(WidgetKind::Battery);
            if (m_gallery)
                m_gallery->refresh();
        }));
    }
    if (m_photos) {
        m_defaultPhotoFolder = m_photos->folder();
        const std::string chosen = base::Settings(m_settingsPath).stringValue(kPhotoFolderKey);
        if (!chosen.empty())
            m_photos->setFolder(chosen);
        m_subscriptions.push_back(m_photos->changed.connect([this] {
            refresh(WidgetKind::Photos);
            if (m_gallery && m_gallery->selectedKind() == WidgetKind::Photos)
                m_gallery->refresh();
        }));
    }
    m_subscriptions.push_back(m_layout->changed.connect([this] { sync(); }));
    const auto workAreasChanged = [this] {
        fitLayout();
        sync();
        if (m_editing)
            placeGallery();
    };
    m_subscriptions.push_back(m_shell->outputsChanged.connect(workAreasChanged));
    // The menu bar and the Dock take their edges after the widgets are placed.
    m_subscriptions.push_back(m_shell->windowManager()->exclusiveZonesChanged.connect(workAreasChanged));
    m_subscriptions.push_back(m_shell->styleChanged.connect([this] {
        for (const std::unique_ptr<Item> &item : m_items) {
            item->glassDark = -1;
            item->frame->requestPaint();
        }
    }));

    m_regrabTimer.setSingleShot(true);
    m_regrabTimer.setInterval(std::chrono::milliseconds(0));
    m_regrabTimer.onTimeout = [this] {
        if (m_editing && m_galleryWindow)
            m_galleryWindow->activate();
    };
    m_clockTimer.onTimeout = [this] { tick(); };
    m_photoTimer.onTimeout = [this] {
        if (m_photos)
            m_photos->next();
    };
    m_statsTimer.onTimeout = [this] {
        if (m_stats)
            m_stats->update(std::chrono::steady_clock::now());
        refresh(WidgetKind::SystemMonitor);
        if (m_gallery && m_gallery->selectedKind() == WidgetKind::SystemMonitor)
            m_gallery->refresh();
    };

    fitLayout();
    sync();
}

DesktopWidgets::~DesktopWidgets()
{
    m_subscriptions.clear();
    if (m_object && m_shell->bus())
        m_shell->bus()->releaseName(kService);
    m_object.reset();
    m_menu.reset();
    m_galleryWindow.reset();
    m_items.clear();
}

bool DesktopWidgets::registerService()
{
    if (m_object)
        return true;
    base::dbus::Connection *bus = m_shell->bus();
    if (!bus)
        return false;
    auto object = std::make_unique<base::dbus::Object>(bus, "/Widgets", kService);
    object->addMethod("edit", [this] { edit(); });
    if (!object->publish() || !bus->requestName(kService, base::dbus::Connection::DoNotQueue)) {
        CF_WARNING(cfWidgets) << "Cannot own" << kService;
        return false;
    }
    m_object = std::move(object);
    return true;
}

DesktopWidgets::Item *DesktopWidgets::item(int id) const
{
    const auto it = std::find_if(m_items.begin(), m_items.end(),
                                 [id](const std::unique_ptr<Item> &item) { return item->id == id; });
    return it != m_items.end() ? it->get() : nullptr;
}

ShellWindow *DesktopWidgets::window(int id) const
{
    const Item *found = item(id);
    return found ? found->window.get() : nullptr;
}

WidgetFrame *DesktopWidgets::frame(int id) const
{
    const Item *found = item(id);
    return found ? found->frame : nullptr;
}

std::string DesktopWidgets::primaryOutput() const
{
    const std::vector<Shell::Output> &outputs = m_shell->outputs();
    return outputs.empty() ? std::string() : outputs.front().name;
}

base::Rect DesktopWidgets::areaOf(const std::string &output) const
{
    const Shell::Output *found = m_shell->output(output);
    return found ? m_shell->workArea(*found) : base::Rect();
}

void DesktopWidgets::fitLayout()
{
    if (m_shell->outputs().empty())
        return;
    std::vector<std::string> names;
    for (const Shell::Output &output : m_shell->outputs())
        names.push_back(output.name);
    m_layout->fit(names, primaryOutput(), [this](const std::string &output) { return areaOf(output); });
}

bool DesktopWidgets::needsStats() const
{
    return shows(WidgetKind::SystemMonitor);
}

bool DesktopWidgets::shows(WidgetKind kind) const
{
    if (m_editing && m_gallery && m_gallery->selectedKind() == kind)
        return true;
    return std::any_of(m_items.begin(), m_items.end(),
                       [kind](const std::unique_ptr<Item> &item) { return item->kind == kind; });
}

void DesktopWidgets::sync()
{
    std::erase_if(m_items, [this](const std::unique_ptr<Item> &item) { return !m_layout->widget(item->id); });
    for (const PlacedWidget &widget : m_layout->widgets()) {
        if (Item *existing = item(widget.id)) {
            place(*existing);
            continue;
        }
        auto created = std::make_unique<Item>();
        Item &added = *created;
        added.id = widget.id;
        added.kind = widget.kind;
        added.size = widget.size;
        added.window = std::make_unique<ShellWindow>(m_shell, wm::WindowRole::Widget);
        auto frame = std::make_unique<WidgetFrame>(createWidgetView(widget.kind, widget.size, m_data));
        added.frame = frame.get();
        added.frame->setEditing(m_editing);
        const int id = widget.id;
        added.frame->onPainted = [this, id] {
            if (Item *painted = item(id))
                applyGlass(*painted);
        };
        added.frame->onDragMoved = [this, id](base::Point delta) {
            if (Item *dragged = item(id))
                dragged->window->setPosition(dragged->window->geometry().topLeft() + delta);
        };
        added.frame->onDropped = [this, id] {
            if (Item *dropped = item(id))
                drop(*dropped);
        };
        added.frame->onClicked = [this, id] {
            if (const Item *clicked = item(id))
                open(clicked->kind);
        };
        added.frame->onRemoveClicked = [this, id] { m_layout->remove(id); };
        added.frame->onContextMenu = [this, id](ui::PointF position) {
            if (Item *pressed = item(id))
                showMenu(*pressed, position);
        };
        added.window->setContentView(std::move(frame));
        m_items.push_back(std::move(created));
        place(added);
        updateInput(added);
        added.window->show();
    }

    updateTimers();
}

void DesktopWidgets::updateTimers()
{
    const bool clock = m_editing || std::any_of(m_items.begin(), m_items.end(), [](const std::unique_ptr<Item> &item) {
                           return item->kind == WidgetKind::Clock;
                       });
    if (!m_items.empty() || m_editing) {
        const auto interval = clock ? kClockTick : kSlowTick;
        if (!m_clockTimer.isActive() || m_clockTimer.interval() != interval)
            m_clockTimer.start(interval);
    } else {
        m_clockTimer.stop();
    }
    if (m_stats && needsStats()) {
        if (!m_statsTimer.isActive())
            m_statsTimer.start(kStatsTick);
    } else {
        m_statsTimer.stop();
    }
    if (m_photos) {
        const bool photos = shows(WidgetKind::Photos);
        m_photos->setActive(photos);
        if (!photos)
            m_photoTimer.stop();
        else if (!m_photoTimer.isActive())
            m_photoTimer.start(kPhotoTick);
    }
}

void DesktopWidgets::place(Item &item)
{
    const PlacedWidget *widget = m_layout->widget(item.id);
    if (!widget)
        return;
    const std::string output = widget->output.empty() ? primaryOutput() : widget->output;
    const base::Rect rect = WidgetLayout::rect(areaOf(output), widget->cell, widget->size);
    const int outset = WidgetFrame::kOutset;
    item.window->setOutput(output);
    item.window->setGeometry(rect.adjusted(-outset, -outset, outset, outset));
}

void DesktopWidgets::applyGlass(Item &item)
{
    const bool dark = ui::Theme::current().darkMode;
    if (int(dark) == item.glassDark)
        return;
    item.glassDark = dark;
    item.window->setBackgroundBlur(item.frame->widgetRect(), int(widget_metrics::kRadius), widgetGlass(dark));
}

void DesktopWidgets::updateInput(Item &item)
{
    base::Region region(item.frame->widgetRect());
    if (m_editing)
        region = base::Region({item.frame->widgetRect(), item.frame->badgeRect()});
    item.window->setInputRegion(region);
}

void DesktopWidgets::refresh(WidgetKind kind)
{
    for (const std::unique_ptr<Item> &item : m_items) {
        if (item->kind == kind)
            item->frame->content()->refresh();
    }
}

void DesktopWidgets::tick()
{
    m_data.now = m_clock();
    refresh(WidgetKind::Clock);
    const int minute = localWallTime(m_data.now).minute;
    if (minute != m_lastMinute) {
        m_lastMinute = minute;
        refresh(WidgetKind::Calendar);
    }
    if (m_gallery && m_editing)
        m_gallery->refresh();
}

void DesktopWidgets::setTwentyFourHour(bool twentyFourHour)
{
    if (m_data.twentyFourHour == twentyFourHour)
        return;
    m_data.twentyFourHour = twentyFourHour;
    refresh(WidgetKind::Clock);
}

void DesktopWidgets::drop(Item &item)
{
    const base::Rect window = item.window->geometry();
    const int outset = WidgetFrame::kOutset;
    const base::Point topLeft(window.x() + outset, window.y() + outset);
    const base::Size size = widgetPixelSize(item.size);
    const Shell::Output *output =
            m_shell->outputAt(base::Point(topLeft.x() + size.width() / 2, topLeft.y() + size.height() / 2));
    const std::string name = output ? output->name : primaryOutput();
    const base::Rect area = areaOf(name);
    if (!m_layout->move(item.id, name, WidgetLayout::nearestCell(area, topLeft, item.size), area))
        place(item);
}

void DesktopWidgets::open(WidgetKind kind)
{
    if (kind == WidgetKind::Photos) {
        openPhoto();
        return;
    }
    const WidgetTarget target = widgetTarget(kind);
    if (!target.settingsPage.empty()) {
        m_shell->openSettings({"-m", target.settingsPage});
        return;
    }
    if (const DesktopEntryPtr entry = m_shell->applications().byId(target.application))
        m_shell->launcher().launch(*entry);
}

void DesktopWidgets::openPhoto()
{
    if (!m_photos || m_photos->path().empty())
        return;
    m_shell->launcher().launchCommand({"xdg-open", m_photos->path()}, m_photos->folder(), {});
}

void DesktopWidgets::choosePhotoFolder()
{
    if (!m_photos || !m_folderChooser)
        return;
    m_folderChooser->choose(tr("Choose a Folder of Photos"), m_photos->folder(),
                            [this](std::optional<std::string> folder) {
                                if (folder)
                                    setPhotoFolder(*folder);
                            });
}

void DesktopWidgets::setPhotoFolder(const std::string &folder)
{
    if (!m_photos)
        return;
    base::Settings settings(m_settingsPath);
    if (folder == m_defaultPhotoFolder)
        settings.remove(kPhotoFolderKey);
    else
        settings.setValue(kPhotoFolderKey, folder);
    settings.sync();
    m_photos->setFolder(folder);
    m_photoTimer.start(kPhotoTick);
}

void DesktopWidgets::showMenu(Item &item, ui::PointF position)
{
    if (m_menu)
        m_menu->close();
    m_menu = std::make_unique<ui::Menu>();
    const int id = item.id;
    if (!m_editing)
        m_menu->addItem(tr("Edit Widgets…"), [this] { edit(); });
    if (item.kind == WidgetKind::Photos && m_photos) {
        if (!m_photos->isEmpty()) {
            m_menu->addItem(tr("Show Next Photo"), [this] {
                m_photos->next();
                // A picture chosen by hand stays its full time.
                m_photoTimer.start(kPhotoTick);
            });
        }
        if (m_folderChooser)
            m_menu->addItem(tr("Choose Folder…"), [this] { choosePhotoFolder(); });
        if (m_photos->folder() != m_defaultPhotoFolder)
            m_menu->addItem(tr("Use the Pictures Folder"), [this] { setPhotoFolder(m_defaultPhotoFolder); });
    }
    m_menu->addItem(tr("Remove Widget"), [this, id] { m_layout->remove(id); });
    const base::Rect window = item.window->geometry();
    const base::Rect area = areaOf(item.window->outputName()).translated(-window.x(), -window.y());
    m_menu->setAvailableGeometry(
            ui::RectF {double(area.x()), double(area.y()), double(area.width()), double(area.height())});
    m_menu->popup(item.window->window(), position);
}

void DesktopWidgets::add(WidgetKind kind, WidgetSize size)
{
    const std::string output = primaryOutput();
    if (!m_layout->add(kind, size, output, areaOf(output)))
        CF_INFO(cfWidgets) << "No room for another widget";
}

void DesktopWidgets::edit()
{
    if (m_editing)
        return;
    m_editing = true;
    for (const std::unique_ptr<Item> &item : m_items) {
        item->frame->setEditing(true);
        updateInput(*item);
    }
    if (!m_galleryWindow) {
        m_galleryWindow = std::make_unique<ShellWindow>(m_shell, wm::WindowRole::Picker);
        auto gallery = std::make_unique<WidgetGallery>(m_data);
        m_gallery = gallery.get();
        m_gallery->onAdd = [this](WidgetKind kind, WidgetSize size) { add(kind, size); };
        m_gallery->onDone = [this] { endEditing(); };
        m_gallery->onPainted = [this] { applyGalleryGlass(); };
        // The System Monitor's previews need readings.
        m_gallery->onSelectionChanged = [this] { updateTimers(); };
        m_galleryWindow->setContentView(std::move(gallery));
        m_galleryWindow->onKeyboardFocusChanged = [this](bool focused) {
            if (focused) {
                m_galleryHadKeyboard = true;
                if (!m_galleryWindow->window()->focusView())
                    m_gallery->setFocus();
            } else if (m_galleryHadKeyboard && m_editing) {
                // A press on a widget takes the keyboard before the widget sees it; the
                // grab goes back once the seat has finished moving its focus.
                if (pointerOverWidget()) {
                    m_regrabTimer.start();
                    return;
                }
                m_galleryHadKeyboard = false;
                endEditing();
            }
        };
        m_galleryWindow->onCloseRequested = [this] { endEditing(); };
    }
    m_galleryHadKeyboard = false;
    m_galleryGlassDark = -1;
    placeGallery();
    m_galleryWindow->show();
    m_gallery->setFocus();
    updateTimers();
}

void DesktopWidgets::endEditing()
{
    if (!m_editing)
        return;
    m_editing = false;
    m_galleryHadKeyboard = false;
    if (m_galleryWindow)
        m_galleryWindow->hide();
    for (const std::unique_ptr<Item> &item : m_items) {
        item->frame->setEditing(false);
        updateInput(*item);
    }
    updateTimers();
}

bool DesktopWidgets::pointerOverWidget() const
{
    const base::PointF cursor = m_shell->seat()->cursorPosition();
    const base::Point point(int(std::floor(cursor.x())), int(std::floor(cursor.y())));
    return std::any_of(m_items.begin(), m_items.end(), [&point](const std::unique_ptr<Item> &item) {
        return item->window->geometry().contains(point);
    });
}

void DesktopWidgets::placeGallery()
{
    const std::string output = primaryOutput();
    const base::Rect area = areaOf(output);
    const base::Size preferred = WidgetGallery::preferredSize();
    const int width = std::min(preferred.width(), std::max(0, area.width() - 2 * kGalleryMargin));
    const int height = std::min(preferred.height(), std::max(0, area.height() - 2 * kGalleryMargin));
    m_galleryWindow->setOutput(output);
    m_galleryWindow->setGeometry(base::Rect(area.x() + (area.width() - width) / 2,
                                            area.bottom() - kGalleryMargin - height, width, height));
    m_galleryGlassDark = -1;
    applyGalleryGlass();
}

void DesktopWidgets::applyGalleryGlass()
{
    const bool dark = ui::Theme::current().darkMode;
    if (int(dark) == m_galleryGlassDark)
        return;
    m_galleryGlassDark = dark;
    const base::Size size = m_galleryWindow->size();
    m_galleryWindow->setBackgroundBlur(base::Rect(0, 0, size.width(), size.height()), int(WidgetGallery::kRadius),
                                       dark ? popupGlass(0.10, 0.10, 0.11, 0.75) : popupGlass(0.95, 0.95, 0.96, 0.75));
}

} // namespace cutefish::shell

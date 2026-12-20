// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_DESKTOP_WIDGETS_H_
#define CUTEFISH_SHELL_WIDGETS_DESKTOP_WIDGETS_H_

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "base/geometry.h"
#include "base/signal.h"
#include "base/timer.h"
#include "shell/shell.h"
#include "shell/widgets/folder_chooser.h"
#include "shell/widgets/photo_library.h"
#include "shell/widgets/system_stats.h"
#include "shell/widgets/widget_batteries.h"
#include "shell/widgets/widget_view.h"

namespace cutefish::base::dbus {
class Object;
}

namespace cutefish::ui {
class Menu;
}

namespace cutefish::shell {

class ShellWindow;
class WidgetFrame;
class WidgetGallery;
class WidgetLayout;

// Widgets on the desktop, each a window of the Widget role over the
// desktop's icons and under every window. Edit mode shows the gallery and a
// remove button on each widget; a widget can be dragged to another cell at
// any time.
class DesktopWidgets : public Component
{
public:
    struct Sources {
        std::unique_ptr<BatterySource> batteries;
        std::unique_ptr<SystemStats> stats;
        std::unique_ptr<PhotoLibrary> photos;
        std::unique_ptr<FolderChooser> folderChooser;
        std::function<std::chrono::system_clock::time_point()> clock;
    };

    // `layoutPath`: the settings file that keeps the layout.
    DesktopWidgets(Shell *shell, std::string layoutPath, Sources sources);
    ~DesktopWidgets() override;

    // org.cutefish.Widgets with its edit method.
    bool registerService();

    WidgetLayout &layout() const { return *m_layout; }
    // The widget window of a layout id, or null.
    ShellWindow *window(int id) const;
    WidgetFrame *frame(int id) const;
    ShellWindow *galleryWindow() const { return m_galleryWindow.get(); }
    WidgetGallery *gallery() const { return m_gallery; }
    PhotoLibrary *photos() const { return m_photos.get(); }

    bool isEditing() const { return m_editing; }
    void edit();
    void endEditing();

    void setTwentyFourHour(bool twentyFourHour);
    // Reads the clock and the sources again, as the timers do.
    void tick();

private:
    struct Item;

    void sync();
    void updateTimers();
    void place(Item &item);
    void applyGlass(Item &item);
    void applyGalleryGlass();
    void updateInput(Item &item);
    void refresh(WidgetKind kind);
    void drop(Item &item);
    void open(WidgetKind kind);
    void showMenu(Item &item, ui::PointF position);
    void add(WidgetKind kind, WidgetSize size);
    void placeGallery();
    bool pointerOverWidget() const;
    void fitLayout();
    base::Rect areaOf(const std::string &output) const;
    std::string primaryOutput() const;
    bool needsStats() const;
    bool shows(WidgetKind kind) const;
    void openPhoto();
    void choosePhotoFolder();
    void setPhotoFolder(const std::string &folder);
    Item *item(int id) const;

    Shell *m_shell;
    std::unique_ptr<WidgetLayout> m_layout;
    std::unique_ptr<BatterySource> m_batteries;
    std::unique_ptr<SystemStats> m_stats;
    std::unique_ptr<PhotoLibrary> m_photos;
    std::unique_ptr<FolderChooser> m_folderChooser;
    std::string m_settingsPath;
    // Where the library looks unless the user chose another folder.
    std::string m_defaultPhotoFolder;
    std::function<std::chrono::system_clock::time_point()> m_clock;
    WidgetData m_data;
    std::vector<std::unique_ptr<Item>> m_items;
    std::unique_ptr<ShellWindow> m_galleryWindow;
    WidgetGallery *m_gallery = nullptr;
    std::unique_ptr<ui::Menu> m_menu;
    bool m_editing = false;
    bool m_galleryHadKeyboard = false;
    int m_galleryGlassDark = -1;
    int m_lastMinute = -1;
    base::Timer m_clockTimer;
    base::Timer m_statsTimer;
    base::Timer m_photoTimer;
    base::Timer m_regrabTimer;
    std::unique_ptr<base::dbus::Object> m_object;
    std::vector<base::Subscription> m_subscriptions;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_DESKTOP_WIDGETS_H_

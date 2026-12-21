// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <algorithm>
#include <chrono>

#include <linux/input-event-codes.h>

#include <gtest/gtest.h>

#include "base/settings.h"
#include "compositor/compositor.h"
#include "compositor/surface.h"
#include "fake_renderer.h"
#include "input/input_manager.h"
#include "input/seat.h"
#include "loop_test_util.h"
#include "scene/node.h"
#include "scene/scene.h"
#include "shell/shell.h"
#include "shell/shell_window.h"
#include "shell/widgets/desktop_widgets.h"
#include "shell/widgets/photo_library.h"
#include "shell/widgets/widget_frame.h"
#include "shell/widgets/widget_gallery.h"
#include "shell/widgets/widget_layout.h"
#include "shell_test_util.h"
#include "shm_test_util.h"
#include "temporary_directory.h"
#include "wm/stacking.h"
#include "wm/window.h"
#include "wm/window_manager.h"

using namespace cutefish;
using shell::PlacedWidget;
using shell::WidgetCell;
using shell::WidgetFrame;
using shell::WidgetGallery;
using shell::WidgetKind;
using shell::WidgetSize;

namespace {

input::Timestamp at(int ms)
{
    return input::Timestamp(std::chrono::milliseconds(ms));
}

const base::Rect kOutput(0, 0, 1440, 960);
constexpr int kMenuBar = 32;
// The first cell's widget, under the menu bar and inside the margin.
const base::Rect kFirstCell(24, kMenuBar + 24, 164, 164);

class DesktopWidgetsTest : public testing::Test
{
protected:
    scene::Scene scene;
    scene::Node *surfaceContainer = scene.root()->addChild(std::make_unique<scene::Node>("surfaces"));
    compositor::Compositor compositor {surfaceContainer};
    testsupport::FakeRenderer renderer;
    input::Seat seat {&compositor};
    input::InputManager input {&seat};
    wm::WindowManager manager {&compositor, &seat};
    test::TemporaryDirectory directory;
    std::unique_ptr<shell::Shell> shell;
    std::vector<std::unique_ptr<compositor::Surface>> surfaces;
    std::shared_ptr<compositor::ShmPool> pool = testsupport::makePool(1 << 22);
    int menuBar = 0;
    wm::Window *application = nullptr;
    shell::DesktopWidgets *widgets = nullptr;
    int ms = 0;

    void SetUp() override
    {
        scene.setSize(kOutput.size());
        manager.setOutputBounds(kOutput);
        manager.setExclusiveZone(&menuBar, wm::ScreenEdge::Top, kMenuBar);
        input.setBounds(kOutput.size());
        input.setEventSink(&manager);
        shell::ShellEnvironment environment {&compositor, &manager, &seat};
        environment.servicesSettings = directory.filePath("services.conf");
        shell = std::make_unique<shell::Shell>(environment);
        application = openApplication(base::Rect(600, 400, 400, 300));

        shell::DesktopWidgets::Sources sources;
        sources.clock = [] { return std::chrono::system_clock::time_point(std::chrono::hours(24 * 20000)); };
        widgets = shell->addComponent(
                std::make_unique<shell::DesktopWidgets>(shell.get(), layoutPath(), std::move(sources)));
        frame();
    }

    void TearDown() override
    {
        shell.reset();
        seat.shutdown();
    }

    std::string layoutPath() const { return directory.filePath("widgets.conf"); }

    void frame() { compositor.updateTextures(renderer); }

    wm::Window *openApplication(const base::Rect &bounds)
    {
        surfaces.push_back(compositor.createSurface());
        compositor::Surface *surface = surfaces.back().get();
        surface->attach(pool->createBuffer(bounds.size(), 0, bounds.width() * 4, render::PixelFormat::Bgrx8888,
                                           nullptr),
                        {});
        surface->commit();
        frame();
        wm::Window *window = manager.createWindow(surface, {.requestedSize = bounds.size(), .applicationId = "app"});
        window->setBounds(bounds);
        window->activate();
        return window;
    }

    void move(double x, double y) { input.onPointerMotionAbsolute(at(++ms), {x, y}); }
    void press() { input.onPointerButton(at(++ms), BTN_LEFT, true); }
    void release() { input.onPointerButton(at(++ms), BTN_LEFT, false); }

    void click(double x, double y)
    {
        move(x, y);
        press();
        release();
        frame();
    }

    void key(uint32_t code)
    {
        input.onKey(at(++ms), code, true);
        input.onKey(at(++ms), code, false);
        frame();
    }

    const PlacedWidget &widget(int index) const { return widgets->layout().widgets().at(size_t(index)); }

    // Where a widget is drawn on the screen.
    base::Rect widgetBounds(int id) const
    {
        const base::Rect window = widgets->window(id)->drawnBounds();
        return widgets->frame(id)->widgetRect().translated(window.topLeft());
    }

    std::ptrdiff_t stackIndex(wm::Window *window) const
    {
        const auto order = manager.windows();
        return std::find(order.begin(), order.end(), window) - order.begin();
    }
};

} // namespace

TEST_F(DesktopWidgetsTest, TheFirstWidgetsSitInTheirCellsUnderEveryWindowOnGlass)
{
    ASSERT_EQ(widgets->layout().widgets().size(), 2u);
    const int clock = widget(0).id;
    const int calendar = widget(1).id;
    EXPECT_EQ(widgetBounds(clock), kFirstCell);
    EXPECT_EQ(widgetBounds(calendar), kFirstCell.translated(180, 0));

    wm::Window *window = widgets->window(clock)->wmWindow();
    EXPECT_EQ(wm::layerFor(window), wm::StackingLayer::Widget);
    EXPECT_LT(stackIndex(window), stackIndex(application));
    EXPECT_TRUE(application->isActive());

    const compositor::Surface *surface = widgets->window(clock)->surface();
    EXPECT_TRUE(surface->glass().enabled);
    EXPECT_EQ(surface->backgroundBlurRect(), widgets->frame(clock)->widgetRect());
    EXPECT_EQ(surface->backgroundBlurRadius(), 22);
}

TEST_F(DesktopWidgetsTest, WidgetsFollowTheMenuBarThatComesUpAfterThem)
{
    const int clock = widget(0).id;
    // At login the widgets can be placed before the menu bar takes its edge.
    manager.clearExclusiveZone(&menuBar);
    frame();
    EXPECT_EQ(widgetBounds(clock), kFirstCell.translated(0, -kMenuBar));

    manager.setExclusiveZone(&menuBar, wm::ScreenEdge::Top, kMenuBar);
    frame();
    EXPECT_EQ(widgetBounds(clock), kFirstCell);
}

TEST_F(DesktopWidgetsTest, AClickOnAWidgetLeavesTheActiveWindowActive)
{
    const base::Rect clock = widgetBounds(widget(0).id);
    click(clock.x() + 80, clock.y() + 80);
    EXPECT_TRUE(application->isActive());
}

TEST_F(DesktopWidgetsTest, ADraggedWidgetSnapsToTheNearestCellAndStaysThere)
{
    const int clock = widget(0).id;
    const base::Rect from = widgetBounds(clock);
    move(from.x() + 80, from.y() + 80);
    press();
    // Over the third column and the second row, a little off.
    for (int step = 1; step <= 4; ++step)
        move(from.x() + 80 + 95 * step, from.y() + 80 + 47 * step);
    frame();
    EXPECT_NE(widgetBounds(clock), from);
    release();
    frame();

    EXPECT_EQ(widgets->layout().widget(clock)->cell, (WidgetCell {2, 1}));
    EXPECT_EQ(widgetBounds(clock), kFirstCell.translated(360, 180));
    const base::Settings saved(layoutPath());
    bool kept = false;
    for (const std::string &group : saved.childGroups()) {
        kept = kept
                || (saved.stringValue(group + "/Kind") == "clock" && saved.intValue(group + "/Column") == 2
                    && saved.intValue(group + "/Row") == 1);
    }
    EXPECT_TRUE(kept);
}

TEST_F(DesktopWidgetsTest, EditModeAddsFromTheGalleryAndRemovesWithTheBadge)
{
    widgets->edit();
    frame();
    ASSERT_TRUE(widgets->galleryWindow());
    EXPECT_TRUE(widgets->galleryWindow()->isShown());
    EXPECT_TRUE(widgets->frame(widget(0).id)->isEditing());

    const base::Size gallery = WidgetGallery::preferredSize();
    const base::Rect galleryBounds = widgets->galleryWindow()->drawnBounds();
    EXPECT_EQ(galleryBounds.size(), gallery);
    EXPECT_EQ(galleryBounds.bottom(), kOutput.bottom() - 24);

    // The clock's small preview, first beside the sidebar and centred on the row.
    const int left = WidgetGallery::kPadding * 3 + WidgetGallery::kSidebarWidth;
    const int top = WidgetGallery::kPadding * 2 + WidgetGallery::kHeaderHeight;
    const int row = gallery.height() - top - WidgetGallery::kPadding * 2 - WidgetGallery::kCaptionHeight;
    click(galleryBounds.x() + left + 82, galleryBounds.y() + top + (row - 164) / 2 + 82);
    ASSERT_EQ(widgets->layout().widgets().size(), 3u);
    const auto added = std::find_if(widgets->layout().widgets().begin(), widgets->layout().widgets().end(),
                                    [](const PlacedWidget &placed) { return placed.cell == WidgetCell {0, 1}; });
    ASSERT_NE(added, widgets->layout().widgets().end());
    EXPECT_EQ(added->kind, WidgetKind::Clock);
    EXPECT_EQ(added->size, WidgetSize::Small);
    ASSERT_TRUE(widgets->window(added->id));

    // A press on a widget keeps editing, though it takes the gallery's keyboard.
    const base::Rect pressed = widgetBounds(widget(0).id);
    click(pressed.x() + 80, pressed.y() + 80);
    EXPECT_TRUE(widgets->isEditing());
    EXPECT_TRUE(test::runUntil([this] { return manager.keyboardGrab() == widgets->galleryWindow()->wmWindow(); }));

    const int calendar = widget(1).id;
    ASSERT_EQ(widgets->layout().widget(calendar)->kind, WidgetKind::Calendar);
    const base::Rect window = widgets->window(calendar)->drawnBounds();
    const base::Rect badge = widgets->frame(calendar)->badgeRect().translated(window.topLeft());
    click(badge.x() + badge.width() / 2, badge.y() + badge.height() / 2);
    EXPECT_FALSE(widgets->layout().widget(calendar));
    EXPECT_FALSE(widgets->window(calendar));

    test::processPendingEvents();
    key(KEY_ESC);
    EXPECT_FALSE(widgets->isEditing());
    EXPECT_FALSE(widgets->galleryWindow()->isShown());
    EXPECT_FALSE(widgets->frame(widget(0).id)->isEditing());
}

TEST_F(DesktopWidgetsTest, PhotosComeFromTheFolderTheUserChose)
{
    const std::string path = directory.filePath("photos-widgets.conf");
    {
        base::Settings settings(path);
        settings.setValue("Photos/Folder", directory.filePath("Trips"));
        settings.sync();
    }
    shell::DesktopWidgets::Sources sources;
    sources.photos = std::make_unique<shell::PhotoLibrary>(directory.filePath("Pictures"));
    auto *chosen = shell->addComponent(std::make_unique<shell::DesktopWidgets>(shell.get(), path, std::move(sources)));
    EXPECT_EQ(chosen->photos()->folder(), directory.filePath("Trips"));
}

// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <chrono>
#include <filesystem>
#include <unistd.h>

#include <linux/input-event-codes.h>

#include <gtest/gtest.h>

#include "base/desktop_entry.h"
#include "base/settings.h"
#include "clipboard/selection.h"
#include "compositor/compositor.h"
#include "compositor/surface.h"
#include "fake_renderer.h"
#include "input/input_manager.h"
#include "input/seat.h"
#include "loop_test_util.h"
#include "scene/node.h"
#include "scene/scene.h"
#include "shell/quicksearch/agent_history.h"
#include "shell/quicksearch/quick_search.h"
#include "shell/quicksearch/quick_search_model.h"
#include "shell/quicksearch/quick_search_view.h"
#include "shell/quicksearch/resume_choice_view.h"
#include "shell/quicksearch/settings_pages.h"
#include "shell/shell.h"
#include "shell/shell_input.h"
#include "shell/shell_window.h"
#include "shell_test_util.h"
#include "shm_test_util.h"
#include "temporary_directory.h"
#include "ui/label.h"
#include "ui/list_view.h"
#include "wm/activation.h"
#include "wm/window.h"
#include "wm/window_manager.h"

using namespace cutefish;
using shell::QuickSearchView;

namespace {

input::Timestamp at(int ms)
{
    return input::Timestamp(std::chrono::milliseconds(ms));
}

const base::Rect kOutput(0, 0, 1440, 960);
constexpr int kMenuBar = 32;
// Centred in the work area below the menu bar, a fifth of the way down it.
constexpr int kLeft = (1440 - QuickSearchView::kWidth) / 2;
constexpr int kTop = kMenuBar + 186;
constexpr int kCollapsed = 68;
constexpr int kOneRow = 125;

std::string receive(clipboard::DataSource &source, const std::string &type)
{
    int fds[2];
    EXPECT_EQ(pipe(fds), 0);
    source.send(type, fds[1]);
    std::string data;
    char buffer[4096];
    test::runUntil([&] {
        const ssize_t count = read(fds[0], buffer, sizeof(buffer));
        if (count > 0) {
            data.append(buffer, size_t(count));
            return false;
        }
        return count == 0;
    });
    close(fds[0]);
    return data;
}

class QuickSearchWindowTest : public testing::Test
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
    shell::QuickSearch *search = nullptr;
    test::FakeApplications *applications = nullptr;
    std::vector<std::string> launched;
    std::vector<std::string> resumed;
    std::vector<std::string> opened;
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
        auto applications = std::make_unique<test::FakeApplications>();
        applications->addSimple("terminal", "Terminal", "utilities-terminal");
        applications->addSimple("firefox", "Firefox", "firefox");
        applications->addSimple("files", "Files", "system-file-manager");
        applications->scan();
        this->applications = applications.get();
        shell->setApplications(std::move(applications));
        application = openApplication(base::Rect(100, 100, 400, 300));

        auto pages = std::make_unique<shell::SettingsPages>(std::vector<std::string> {
                "printf", "%s", "wlan\tWi-Fi\twireless\t\nfonts\tFonts\ttypeface\tAppearance\n"});
        directory.write("claude/projects/-home-me-zoo/5f0c9d1e-0000-4000-8000-000000000003.jsonl",
                        R"({"type":"user","message":{"content":"Paint the zebra crossing"},)"
                        R"("sessionId":"5f0c9d1e-0000-4000-8000-000000000003","cwd":"/home/me/zoo"})"
                        "\n");
        auto history = std::make_unique<shell::AgentHistory>(shell::AgentHistoryPaths {
                directory.filePath("claude"), directory.filePath("codex"), directory.filePath("opencode"),
                directory.filePath("quicksearch.conf")});
        search = shell->addComponent(
                std::make_unique<shell::QuickSearch>(shell.get(), std::move(pages), std::move(history)));
        search->setHome(directory.filePath("home"));
        search->model().actions.launchApplication = [this](const base::DesktopEntry &entry) {
            launched.push_back(entry.id);
        };
        search->model().actions.openSettingsPage = [this](const std::string &page) { opened.push_back(page); };
        search->model().actions.resumeConversation = [this](shell::Agent, const std::string &id,
                                                            const std::string &directory) {
            resumed.push_back(id + " in " + directory);
        };
        frame();
    }

    void TearDown() override
    {
        shell.reset();
        seat.shutdown();
    }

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

    // Opened with the Settings pages in.
    void open()
    {
        search->toggle();
        ASSERT_TRUE(test::runUntil([this] { return !search->settingsPages().pages().empty(); }));
        frame();
    }

    void move(double x, double y) { input.onPointerMotionAbsolute(at(++ms), {x, y}); }

    void click(double x, double y)
    {
        move(x, y);
        input.onPointerButton(at(++ms), BTN_LEFT, true);
        input.onPointerButton(at(++ms), BTN_LEFT, false);
    }

    void key(uint32_t code)
    {
        input.onKey(at(++ms), code, true);
        input.onKey(at(++ms), code, false);
    }

    void type(std::initializer_list<uint32_t> codes)
    {
        for (uint32_t code : codes)
            key(code);
        frame();
    }

    QuickSearchView *view() const { return search->view(); }
    base::Rect bounds() const { return search->window()->wmWindow()->bounds(); }

    base::PointF rowCentre(int row) const
    {
        const base::Rect window = search->window()->drawnBounds();
        return base::PointF(window.x() + 200, window.y() + 69 + QuickSearchView::kRowHeight * row + 22);
    }
};

} // namespace

TEST_F(QuickSearchWindowTest, OpensCollapsedAboveTheCentreBorrowingTheKeyboard)
{
    EXPECT_FALSE(search->isOpen());
    open();
    ASSERT_TRUE(search->isOpen());
    wm::Window *window = search->window()->wmWindow();
    ASSERT_NE(nullptr, window);
    EXPECT_EQ(wm::WindowRole::Picker, window->role());
    EXPECT_EQ(base::Rect(kLeft, kTop, QuickSearchView::kWidth, kCollapsed), window->bounds());

    EXPECT_EQ(application, manager.activation()->activeWindow());
    EXPECT_EQ(window, manager.keyboardGrab());
    EXPECT_EQ(search->window(), shell->input()->keyboardWindow());
    EXPECT_TRUE(view()->field()->hasFocus());
    EXPECT_FALSE(view()->list()->isVisible());

    EXPECT_TRUE(search->window()->surface()->glass().enabled);
    EXPECT_EQ(base::Rect(0, 0, QuickSearchView::kWidth, kCollapsed), search->window()->surface()->backgroundBlurRect());
    EXPECT_EQ(18, search->window()->surface()->backgroundBlurRadius());

    search->toggle();
    EXPECT_FALSE(search->isOpen());
}

TEST_F(QuickSearchWindowTest, GrowsWithTheResultsAndShrinksWhenCleared)
{
    open();
    type({KEY_F, KEY_I});
    EXPECT_EQ("fi", view()->field()->text());
    // Files and Firefox, then the Wi-Fi page.
    ASSERT_EQ(3, search->model().count());
    EXPECT_TRUE(view()->list()->isVisible());
    EXPECT_EQ(3u, view()->list()->rowCount());
    const int threeRows = kOneRow + 2 * QuickSearchView::kRowHeight;
    EXPECT_EQ(base::Rect(kLeft, kTop, QuickSearchView::kWidth, threeRows), bounds());
    EXPECT_EQ(base::Rect(0, 0, QuickSearchView::kWidth, threeRows), search->window()->surface()->backgroundBlurRect());

    type({KEY_Z, KEY_Z});
    EXPECT_EQ(0, search->model().count());
    EXPECT_TRUE(view()->emptyLabel()->isVisible());
    EXPECT_EQ("No Results", view()->emptyLabel()->text());
    EXPECT_EQ(kOneRow, bounds().height());

    key(KEY_ESC);
    frame();
    EXPECT_TRUE(view()->field()->text().empty());
    EXPECT_TRUE(search->isOpen());
    EXPECT_EQ(kCollapsed, bounds().height());

    key(KEY_ESC);
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(application->rootSurface(), seat.focusedSurface());
}

TEST_F(QuickSearchWindowTest, ReturnLaunchesTheSelectedApplicationAndCloses)
{
    open();
    type({KEY_F, KEY_I});
    key(KEY_DOWN);
    EXPECT_EQ(1, view()->currentIndex());
    key(KEY_ENTER);
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(std::vector<std::string> {"firefox"}, launched);
    EXPECT_EQ(application->rootSurface(), seat.focusedSurface());

    open();
    EXPECT_TRUE(view()->field()->text().empty());
    EXPECT_EQ(0, view()->currentIndex());
}

TEST_F(QuickSearchWindowTest, ResultsArrivingLaterKeepTheSelection)
{
    open();
    type({KEY_F, KEY_I});
    key(KEY_DOWN);
    ASSERT_EQ(1, view()->currentIndex());
    int changes = 0;
    const base::Subscription subscription = search->model().changed.connect([&changes] { ++changes; });
    search->settingsPages().reload();
    ASSERT_TRUE(test::runUntil([&changes] { return changes > 0; }));
    EXPECT_EQ(1, view()->currentIndex());
    key(KEY_ENTER);
    EXPECT_EQ(std::vector<std::string> {"firefox"}, launched);
}

TEST_F(QuickSearchWindowTest, OpensSettingsPages)
{
    open();
    type({KEY_T, KEY_Y, KEY_P, KEY_E});
    ASSERT_EQ(1, search->model().count());
    EXPECT_EQ("Fonts", search->model().results()[0].title);
    key(KEY_ENTER);
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(std::vector<std::string> {"fonts"}, opened);
}

TEST_F(QuickSearchWindowTest, ResumesAgentConversations)
{
    open();
    ASSERT_TRUE(test::runUntil([this] { return !search->agentHistory().isRefreshing(); }));
    type({KEY_Z, KEY_E, KEY_B});
    ASSERT_TRUE(test::runUntil([this] { return search->model().count() == 1; }));
    const shell::QuickSearchResult &result = search->model().results()[0];
    EXPECT_EQ(shell::QuickSearchResult::Kind::Conversation, result.kind);
    EXPECT_EQ("Paint the zebra crossing", result.title);
    EXPECT_EQ("Claude Code · zoo", result.subtitle);
    key(KEY_ENTER);
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(std::vector<std::string> {"5f0c9d1e-0000-4000-8000-000000000003 in /home/me/zoo"}, resumed);
}

TEST_F(QuickSearchWindowTest, OpensTheAppOrAsksWhenTheSettingsSay)
{
    applications->addSimple("com.anthropic.Claude", "Claude", "claude");
    ASSERT_TRUE(directory.write("home/.local/bin/claude", "#!/bin/sh\n"));
    std::filesystem::permissions(directory.filePath("home/.local/bin/claude"), std::filesystem::perms::owner_all);
    const auto findConversation = [this] {
        open();
        ASSERT_TRUE(test::runUntil([this] { return !search->agentHistory().isRefreshing(); }));
        type({KEY_Z, KEY_E, KEY_B});
        ASSERT_TRUE(test::runUntil([this] { return search->model().count() == 1; }));
    };

    findConversation();
    key(KEY_ENTER);
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(1u, resumed.size());

    {
        base::Settings settings(directory.filePath("quicksearch.conf"));
        settings.setValue(shell::resumeTargetKey(shell::Agent::ClaudeCode), "ask");
        settings.sync();
    }
    findConversation();
    key(KEY_ENTER);
    frame();
    EXPECT_TRUE(search->isOpen());
    EXPECT_TRUE(view()->isAsking());
    EXPECT_EQ(1u, resumed.size());
    EXPECT_EQ(QuickSearchView::kPadding * 3 + QuickSearchView::kHeaderHeight + 1
                      + shell::ResumeChoiceView::kRows * QuickSearchView::kRowHeight,
              bounds().height());
    EXPECT_EQ(0, view()->resumeChoice()->current());

    key(KEY_ESC);
    EXPECT_FALSE(view()->isAsking());
    EXPECT_TRUE(search->isOpen());
    EXPECT_EQ("zeb", view()->field()->text());

    key(KEY_ENTER);
    key(KEY_DOWN);
    key(KEY_SPACE);
    EXPECT_EQ(1, view()->resumeChoice()->current());
    EXPECT_TRUE(view()->resumeChoice()->remembers());
    key(KEY_ENTER);
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(2u, resumed.size());
    EXPECT_EQ("terminal", base::Settings(directory.filePath("quicksearch.conf"))
                                  .stringValue(shell::resumeTargetKey(shell::Agent::ClaudeCode)));

    findConversation();
    key(KEY_ENTER);
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(3u, resumed.size());

    findConversation();
    input.onKey(at(++ms), KEY_LEFTSHIFT, true);
    key(KEY_ENTER);
    input.onKey(at(++ms), KEY_LEFTSHIFT, false);
    EXPECT_TRUE(view()->isAsking());
    EXPECT_FALSE(view()->resumeChoice()->remembers());
}

TEST_F(QuickSearchWindowTest, ReturnCopiesTheCalculation)
{
    open();
    type({KEY_9, KEY_MINUS, KEY_4});
    ASSERT_EQ(1, search->model().count());
    EXPECT_EQ("9-4 = 5", search->model().results()[0].title);
    key(KEY_ENTER);
    EXPECT_FALSE(search->isOpen());
    const auto source = seat.selection()->source();
    ASSERT_TRUE(source);
    EXPECT_EQ("5", receive(*source, "text/plain"));
}

TEST_F(QuickSearchWindowTest, ThePointerSelectsOnlyOnceItMovesAndAClickActivates)
{
    open();
    type({KEY_F, KEY_I});
    const base::PointF second = rowCentre(1);
    move(second.x(), second.y());
    EXPECT_EQ(0, view()->currentIndex());
    move(second.x() + 1, second.y());
    EXPECT_EQ(1, view()->currentIndex());
    click(second.x() + 1, second.y());
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(std::vector<std::string> {"firefox"}, launched);
}

TEST_F(QuickSearchWindowTest, APressOutsideClosesIt)
{
    open();
    click(200, 200);
    EXPECT_FALSE(search->isOpen());
    EXPECT_EQ(application, manager.activation()->activeWindow());
}

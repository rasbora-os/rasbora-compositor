// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/quick_search.h"

#include <cmath>

#include <pwd.h>
#include <unistd.h>

#include "base/dbus.h"
#include "base/settings.h"
#include "base/desktop_entry.h"
#include "base/logging.h"
#include "clipboard/selection.h"
#include "clipboard/stored_source.h"
#include "input/seat.h"
#include "shell/common/app_launcher.h"
#include "shell/common/applications.h"
#include "shell/common/task_manager.h"
#include "shell/common/task_windows.h"
#include "shell/quicksearch/agent_history.h"
#include "shell/quicksearch/agent_opencode.h"
#include "shell/quicksearch/quick_search_view.h"
#include "shell/quicksearch/settings_pages.h"
#include "shell/shell_data.h"
#include "shell/shell_window.h"
#include "ui/application.h"
#include "ui/theme.h"

namespace cutefish::shell {

static const base::LogCategory cfQuickSearch("cutefish.shell.quicksearch");

static constexpr const char *kService = "org.cutefish.QuickSearch";

QuickSearch::QuickSearch(Shell *shell, std::unique_ptr<SettingsPages> settingsPages,
                         std::unique_ptr<AgentHistory> agentHistory)
    : m_shell(shell)
    , m_settingsPages(std::move(settingsPages))
    , m_agentHistory(std::move(agentHistory))
    , m_model(std::make_unique<QuickSearchModel>(shell->applications(), *m_settingsPages, m_agentHistory.get()))
{
    const struct passwd *user = getpwuid(getuid());
    m_home = user && user->pw_dir ? user->pw_dir : std::string();
    m_model->actions.launchApplication = [this](const base::DesktopEntry &entry) {
        if (entry.bundle && entry.exec.empty())
            ApplicationLauncher::openInFileManager(entry.path);
        else
            m_shell->launcher().launch(entry);
    };
    m_model->actions.openSettingsPage = [this](const std::string &page) {
        m_shell->openSettings({"-m", page});
    };
    m_model->actions.copyText = [this](const std::string &text) { copyText(text); };
    m_model->actions.resumeConversation = [this](Agent agent, const std::string &id, const std::string &directory) {
        resumeConversation(agent, id, directory);
    };

    m_window = std::make_unique<ShellWindow>(shell, wm::WindowRole::Picker);
    auto view = std::make_unique<QuickSearchView>(*m_model);
    m_view = view.get();
    m_view->onCloseRequested = [this] { close(); };
    m_view->onActivated = [this](int row, bool choose) { activate(row, choose); };
    m_view->onResumeChosen = [this](ResumeTarget target, bool remember) { resumeChosen(target, remember); };
    m_view->onHeightChanged = [this] {
        if (isOpen())
            place();
    };
    m_view->onPainted = [this] { applyGlass(); };
    m_window->setContentView(std::move(view));
    m_window->setSize(geometry().size());
    m_window->onKeyboardFocusChanged = [this](bool focused) {
        if (focused) {
            m_hadKeyboard = true;
        } else if (m_hadKeyboard && isOpen()) {
            m_hadKeyboard = false;
            close();
        }
    };
    m_window->onCloseRequested = [this] { close(); };
    applyGlass();

    m_subscriptions.push_back(m_shell->outputsChanged.connect([this] {
        if (isOpen())
            place();
    }));
    m_subscriptions.push_back(
            ui::Application::instance()->languageChanged.connect([this] { m_settingsPages->reload(); }));
    // Reading the history takes a moment the first time; better before the search opens.
    m_agentHistory->refresh();
}

QuickSearch::~QuickSearch()
{
    m_subscriptions.clear();
    if (m_object && m_shell->bus())
        m_shell->bus()->releaseName(kService);
    m_object.reset();
    m_window.reset();
    m_model.reset();
}

bool QuickSearch::registerService()
{
    if (m_object)
        return true;
    base::dbus::Connection *bus = m_shell->bus();
    if (!bus)
        return false;
    auto object = std::make_unique<base::dbus::Object>(bus, "/QuickSearch", kService);
    object->addMethod("toggle", [this] { toggle(); });
    if (!object->publish() || !bus->requestName(kService, base::dbus::Connection::DoNotQueue)) {
        CF_WARNING(cfQuickSearch) << "Cannot own" << kService;
        return false;
    }
    m_object = std::move(object);
    return true;
}

bool QuickSearch::isOpen() const
{
    return m_window->isShown();
}

base::Rect QuickSearch::geometry() const
{
    const int width = QuickSearchView::kWidth;
    const int height = m_view ? m_view->preferredHeight() : 0;
    const Shell::Output *output = m_shell->output({});
    if (!output)
        return base::Rect(0, 0, width, height);
    const base::Rect area = m_shell->workArea(*output);
    return base::Rect(int(std::lround(area.x() + (area.width() - width) / 2.0)),
                      int(std::lround(area.y() + area.height() / 5.0)), width, height);
}

void QuickSearch::place()
{
    m_window->setGeometry(geometry());
    applyGlass();
}

void QuickSearch::applyGlass()
{
    const bool dark = ui::Theme::current().darkMode;
    const int height = m_window->size().height();
    if (int(dark) == m_glassDark && height == m_glassHeight)
        return;
    m_glassDark = dark;
    m_glassHeight = height;
    const render::GlassParams glass = dark ? popupGlass(0.10, 0.10, 0.11, 0.75)
                                           : popupGlass(0.90, 0.90, 0.92, 0.72);
    m_window->setBackgroundBlur(base::Rect(0, 0, QuickSearchView::kWidth, height),
                                int(QuickSearchView::kCardRadius), glass);
}

void QuickSearch::open()
{
    if (isOpen())
        return;
    m_settingsPages->load();
    m_agentHistory->refresh();
    m_hadKeyboard = false;
    m_view->reset();
    place();
    // Mapping a picker takes the keyboard grab.
    m_window->show();
}

void QuickSearch::close()
{
    m_hadKeyboard = false;
    m_window->hide();
}

void QuickSearch::toggle()
{
    if (isOpen())
        close();
    else
        open();
}

void QuickSearch::activate(int row, bool choose)
{
    if (row >= 0 && row < m_model->count()) {
        const QuickSearchResult &result = m_model->results()[size_t(row)];
        if (result.kind == QuickSearchResult::Kind::Conversation) {
            const DesktopEntryPtr app = m_shell->applications().byId(agentAppId(result.agent));
            const std::string remembered = choose ? std::string(resumeTargetName(ResumeTarget::Ask))
                                                  : base::Settings(m_agentHistory->paths().settings)
                                                            .stringValue(resumeTargetKey(result.agent));
            m_resumeTarget = resumeTarget(app && !app->exec.empty(), hasAgentCommand(result.agent, m_home),
                                          remembered);
            if (m_resumeTarget == ResumeTarget::Ask) {
                m_asked = result;
                m_view->askResumeTarget(app->name, app->icon);
                return;
            }
        }
    }
    // The keyboard goes back before what starts takes it.
    close();
    m_model->activate(row);
}

void QuickSearch::resumeChosen(ResumeTarget target, bool remember)
{
    if (remember) {
        base::Settings settings(m_agentHistory->paths().settings);
        settings.setValue(resumeTargetKey(m_asked.agent), resumeTargetName(target));
        settings.sync();
    }
    m_resumeTarget = target;
    const QuickSearchResult asked = m_asked;
    close();
    if (m_model->actions.resumeConversation)
        m_model->actions.resumeConversation(asked.agent, asked.target, asked.directory);
}

void QuickSearch::resumeConversation(Agent agent, const std::string &id, const std::string &directory)
{
    // The id goes into a shell command, so it may only be what the agents write.
    const bool valid = agent == Agent::OpenCode
                               ? isOpenCodeSessionId(id)
                               : !id.empty() && id.find_first_not_of("0123456789abcdefABCDEF-") == std::string::npos;
    if (!valid) {
        CF_WARNING(cfQuickSearch) << "Not resuming a conversation with the id" << id;
        return;
    }
    if (m_resumeTarget == ResumeTarget::App) {
        openInApp(agent, id);
        return;
    }
    std::string command;
    switch (agent) {
    case Agent::ClaudeCode:
        command = "claude --resume " + id;
        break;
    case Agent::Codex:
        command = "codex resume " + id;
        break;
    case Agent::OpenCode:
        command = "opencode --session " + id;
        break;
    }
    // A login shell finds the agent where the person's profile puts it on
    // the path, such as ~/.local/bin.
    const struct passwd *user = getpwuid(getuid());
    const std::string shell = user && user->pw_shell && *user->pw_shell ? user->pw_shell : "/bin/sh";
    m_shell->launcher().launchCommand({"cutefish-terminal", "--workdir", directory, "-e", shell, "-l", "-c", command},
                                      directory, "cutefish-terminal");
}

void QuickSearch::openInApp(Agent agent, const std::string &id)
{
    const std::string appId = agentAppId(agent);
    const DesktopEntryPtr entry = m_shell->applications().byId(appId);
    if (!entry || entry->exec.empty())
        return;
    m_shell->launcher().launch(*entry, {agentAppLink(agent, id)});
    // An app already running takes the link from the new process, which has
    // no activation token to give it, so the window is raised here.
    TaskWindows &windows = m_shell->tasks().taskWindows();
    const std::vector<uint64_t> open = m_shell->tasks().windows(appId);
    for (uint64_t window : open) {
        const TaskWindow *client = windows.window(window);
        if (client && client->hidden)
            windows.setHidden(window, false);
    }
    if (!open.empty())
        windows.activate(open.front());
}

void QuickSearch::copyText(const std::string &text)
{
    clipboard::SelectionController *selection = m_shell->seat() ? m_shell->seat()->selection() : nullptr;
    if (!selection)
        return;
    auto source = std::make_shared<clipboard::StoredSource>();
    for (const char *type : {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "STRING", "TEXT"}) {
        source->offer(type);
        source->payloads[type] = text;
    }
    selection->setSource(source);
}

} // namespace cutefish::shell

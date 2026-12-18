// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_H_
#define CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_H_

#include <memory>
#include <vector>

#include "base/geometry.h"
#include "base/signal.h"
#include "shell/quicksearch/agent_conversation.h"
#include "shell/shell.h"

namespace cutefish::base::dbus {
class Object;
}

namespace cutefish::shell {

class AgentHistory;
class QuickSearchModel;
class QuickSearchView;
class SettingsPages;
class ShellWindow;

// Finds applications, Settings pages and agent conversations, and
// calculates. As a Picker window it only borrows the keyboard; losing it
// while shown closes the search.
class QuickSearch : public Component
{
public:
    QuickSearch(Shell *shell, std::unique_ptr<SettingsPages> settingsPages,
                std::unique_ptr<AgentHistory> agentHistory);
    ~QuickSearch() override;

    // org.cutefish.QuickSearch with its toggle method.
    bool registerService();

    QuickSearchModel &model() const { return *m_model; }
    SettingsPages &settingsPages() const { return *m_settingsPages; }
    AgentHistory &agentHistory() const { return *m_agentHistory; }
    ShellWindow *window() const { return m_window.get(); }
    QuickSearchView *view() const { return m_view; }

    bool isOpen() const;
    void open();
    void close();
    void toggle();

    // Centred across the primary output's work area, a fifth of the way
    // down; it grows downwards.
    base::Rect geometry() const;

private:
    void place();
    void applyGlass();
    void activate(int row);
    void copyText(const std::string &text);
    void resumeConversation(Agent agent, const std::string &id, const std::string &directory);
    // False when Claude Desktop is not installed.
    bool openInClaudeDesktop(const std::string &id);

    Shell *m_shell;
    std::unique_ptr<SettingsPages> m_settingsPages;
    std::unique_ptr<AgentHistory> m_agentHistory;
    std::unique_ptr<QuickSearchModel> m_model;
    std::unique_ptr<ShellWindow> m_window;
    QuickSearchView *m_view = nullptr;
    std::unique_ptr<base::dbus::Object> m_object;
    // The keyboard arrives after the window maps; only losing it counts.
    bool m_hadKeyboard = false;
    int m_glassDark = -1;
    int m_glassHeight = 0;
    std::vector<base::Subscription> m_subscriptions;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_H_

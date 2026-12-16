// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_MODEL_H_
#define CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_MODEL_H_

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "base/signal.h"
#include "base/thread_pool.h"
#include "shell/quicksearch/agent_conversation.h"

namespace cutefish::base {
struct DesktopEntry;
}

namespace cutefish::shell {

class AgentHistory;
class Applications;
class SettingsPages;
struct AgentSearchHit;
struct SearchQuery;

struct QuickSearchResult {
    enum class Kind {
        Calculation,
        Application,
        SettingsPage,
        Conversation,
    };

    Kind kind = Kind::Application;
    std::string title;
    std::string subtitle;
    // A theme icon name.
    std::string iconName;
    // The application's id, the page's name, the calculated number, or the
    // conversation's id.
    std::string target;
    Agent agent = Agent::ClaudeCode;
    // Where a conversation resumes.
    std::string directory;
};

struct QuickSearchActions {
    std::function<void(const base::DesktopEntry &entry)> launchApplication;
    std::function<void(const std::string &page)> openSettingsPage;
    std::function<void(const std::string &text)> copyText;
    std::function<void(Agent agent, const std::string &id, const std::string &directory)> resumeConversation;
};

// The calculation first, then applications, then Settings pages, each ranked
// by how well its title matches, then the agent conversations, which arrive
// after the rest.
class QuickSearchModel
{
public:
    static constexpr size_t kMaxApplications = 8;
    static constexpr size_t kMaxSettingsPages = 6;
    static constexpr size_t kMaxConversations = 5;

    QuickSearchModel(Applications &applications, SettingsPages &settingsPages,
                     AgentHistory *agentHistory = nullptr);
    ~QuickSearchModel();

    void setQuery(std::string_view query);
    const std::string &query() const { return m_query; }
    const std::vector<QuickSearchResult> &results() const { return m_results; }
    int count() const { return int(m_results.size()); }

    // False when the row is gone, or its application or page is.
    bool activate(int row);

    QuickSearchActions actions;
    base::Signal<> changed;

private:
    void update();
    void addCalculation();
    void addApplications(const SearchQuery &query);
    void addSettingsPages(const SearchQuery &query);
    void searchConversations();
    void showConversations(const std::vector<AgentSearchHit> &hits);
    std::string settingsIcon() const;
    std::string agentIcon(Agent agent) const;

    Applications &m_applications;
    SettingsPages &m_settingsPages;
    AgentHistory *m_agentHistory;
    std::string m_query;
    std::vector<QuickSearchResult> m_results;
    // How many of the results are not conversations.
    size_t m_localResults = 0;
    std::vector<QuickSearchResult> m_conversations;
    base::Job m_conversationSearch;
    std::vector<base::Subscription> m_subscriptions;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_QUICK_SEARCH_MODEL_H_

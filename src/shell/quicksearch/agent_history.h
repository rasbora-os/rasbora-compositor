// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_AGENT_HISTORY_H_
#define CUTEFISH_SHELL_QUICKSEARCH_AGENT_HISTORY_H_

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/signal.h"
#include "base/thread_pool.h"
#include "shell/quicksearch/agent_conversation.h"

namespace cutefish::shell {

using AgentConversations = std::vector<std::shared_ptr<const AgentConversation>>;

struct AgentSearchHit {
    std::shared_ptr<const AgentConversation> conversation;
    // On one line, around the match in a message; empty when the title
    // matched.
    std::string excerpt;
};

// The conversations whose title, or one of whose messages, has every word of
// the query at the start of a word; the title before a message, the query
// as one phrase before its words apart, then the newest first.
std::vector<AgentSearchHit> searchConversations(const AgentConversations &conversations, std::string_view query,
                                                size_t limit);

struct AgentHistoryPaths {
    // Claude Code's directory, with projects/ in it.
    std::string claude;
    // Codex's, with sessions/ and archived_sessions/.
    std::string codex;
    // OpenCode's data directory, with opencode.db in it.
    std::string opencode;
    // Where Settings turns the search off.
    std::string settings;

    // ~/.claude, ~/.codex, ~/.local/share/opencode and
    // ~/.config/cutefish/quicksearch.conf.
    static AgentHistoryPaths defaults();
};

// The conversations of Claude Code, Codex and OpenCode on this computer, read
// in the background. Each refresh reads only what was added to a file since the
// last.
class AgentHistory
{
public:
    // In the settings file; true when it is missing.
    static constexpr const char *kEnabledKey = "AgentConversations/Enabled";

    explicit AgentHistory(AgentHistoryPaths paths = AgentHistoryPaths::defaults());
    ~AgentHistory();

    AgentHistory(const AgentHistory &) = delete;
    AgentHistory &operator=(const AgentHistory &) = delete;

    // Reads the setting and what changed; a refresh asked for while one runs
    // follows it.
    void refresh();
    bool isRefreshing() const { return m_refresh.isPending(); }

    const AgentHistoryPaths &paths() const { return m_paths; }

    // False once a refresh found the search turned off; nothing is kept then.
    bool isEnabled() const { return m_enabled; }
    // The newest first.
    const AgentConversations &conversations() const { return *m_conversations; }

    // Answers on this thread's loop unless the job goes first.
    base::Job search(std::string query, size_t limit, std::function<void(std::vector<AgentSearchHit> hits)> done) const;

    // After a refresh changed the conversations or the setting.
    base::Signal<> changed;

private:
    struct Files;
    struct Refreshed;

    void finishRefresh(Refreshed refreshed);

    AgentHistoryPaths m_paths;
    // Only the refresh running touches it.
    std::shared_ptr<Files> m_files;
    std::shared_ptr<const AgentConversations> m_conversations;
    bool m_enabled = true;
    bool m_refreshAgain = false;
    base::Job m_refresh;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_AGENT_HISTORY_H_

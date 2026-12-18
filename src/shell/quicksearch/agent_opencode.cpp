// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/agent_opencode.h"

#include <algorithm>
#include <cctype>
#include <utility>

#include <sqlite3.h>

#include "base/logging.h"
#include "base/strings.h"
#include "shell/quicksearch/search_text.h"

namespace cutefish::shell {

static const base::LogCategory cfQuickSearch("cutefish.shell.quicksearch");

namespace {

constexpr size_t kTitleLength = 120;
constexpr int kBusyTimeoutMilliseconds = 250;

// OpenCode names a session before it has a title.
constexpr std::string_view kPlaceholderTitles[] = {"New session - ", "Child session - "};

class Database
{
public:
    explicit Database(const std::string &path)
    {
        if (sqlite3_open_v2(path.c_str(), &m_handle, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK)
            return;
        sqlite3_busy_timeout(m_handle, kBusyTimeoutMilliseconds);
        m_open = true;
    }

    ~Database() { sqlite3_close(m_handle); }

    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    bool isOpen() const { return m_open; }
    sqlite3 *handle() const { return m_handle; }

private:
    sqlite3 *m_handle = nullptr;
    bool m_open = false;
};

class Statement
{
public:
    Statement(const Database &database, const char *sql)
    {
        if (sqlite3_prepare_v2(database.handle(), sql, -1, &m_statement, nullptr) != SQLITE_OK) {
            CF_DEBUG(cfQuickSearch) << "OpenCode database:" << sqlite3_errmsg(database.handle());
            m_statement = nullptr;
        }
    }

    ~Statement() { sqlite3_finalize(m_statement); }

    Statement(const Statement &) = delete;
    Statement &operator=(const Statement &) = delete;

    bool isValid() const { return m_statement != nullptr; }
    void bind(int index, const std::string &text)
    {
        sqlite3_bind_text(m_statement, index, text.c_str(), -1, SQLITE_TRANSIENT);
    }

    bool step() { return sqlite3_step(m_statement) == SQLITE_ROW; }
    int64_t integer(int column) const { return sqlite3_column_int64(m_statement, column); }

    std::string text(int column) const
    {
        const unsigned char *value = sqlite3_column_text(m_statement, column);
        return value ? std::string(reinterpret_cast<const char *>(value), size_t(sqlite3_column_bytes(m_statement, column)))
                     : std::string();
    }

private:
    sqlite3_stmt *m_statement = nullptr;
};

bool isPlaceholderTitle(std::string_view title)
{
    return std::any_of(std::begin(kPlaceholderTitles), std::end(kPlaceholderTitles),
                       [title](std::string_view placeholder) { return title.starts_with(placeholder); });
}

// What the person and OpenCode said, in order: a user message is one text, an
// assistant message is the text parts it was written in; tool calls and
// reasoning are other kinds of part.
std::vector<AgentMessage> readMessages(const Database &database, const std::string &sessionId, std::string &firstPrompt)
{
    Statement statement(database,
                        "SELECT m.type, m.seq, json_extract(m.data, '$.text'), json_extract(p.data, '$.text') "
                        "FROM session_message m "
                        "LEFT JOIN session_part p ON p.message_id = m.id AND p.type = 'text' "
                        "WHERE m.session_id = ?1 AND m.type IN ('user', 'assistant') "
                        "ORDER BY m.seq, p.ordinal");
    std::vector<AgentMessage> messages;
    if (!statement.isValid())
        return messages;
    statement.bind(1, sessionId);

    int64_t currentSeq = -1;
    std::string assistantText;
    const auto flushAssistant = [&] {
        const std::string_view trimmed = base::strings::trimmed(assistantText);
        if (!trimmed.empty())
            messages.push_back(agentMessage(std::string(trimmed)));
        assistantText.clear();
    };
    while (statement.step()) {
        const int64_t seq = statement.integer(1);
        if (seq != currentSeq) {
            flushAssistant();
            currentSeq = seq;
        }
        if (statement.text(0) == "user") {
            const std::string text(base::strings::trimmed(statement.text(2)));
            if (text.empty())
                continue;
            if (firstPrompt.empty())
                firstPrompt = singleLine(text, kTitleLength);
            messages.push_back(agentMessage(text));
        } else {
            const std::string part = statement.text(3);
            if (part.empty())
                continue;
            if (!assistantText.empty())
                assistantText += '\n';
            assistantText += part;
        }
    }
    flushAssistant();
    return messages;
}

} // namespace

bool isOpenCodeSessionId(const std::string &id)
{
    constexpr std::string_view prefix = "ses_";
    return id.size() > prefix.size() && id.starts_with(prefix)
           && std::all_of(id.begin() + prefix.size(), id.end(), [](unsigned char c) { return std::isalnum(c) != 0; });
}

std::vector<std::shared_ptr<const AgentConversation>> readOpenCodeSessions(const std::string &databasePath,
                                                                          OpenCodeSessions &state)
{
    std::vector<std::shared_ptr<const AgentConversation>> result;
    Database database(databasePath);
    if (!database.isOpen()) {
        state.byId.clear();
        return result;
    }
    Statement sessions(database,
                       "SELECT id, directory, title, time_updated FROM session_v2 "
                       "WHERE parent_id IS NULL AND time_archived IS NULL");
    if (!sessions.isValid()) {
        state.byId.clear();
        return result;
    }

    std::map<std::string, OpenCodeSessions::Entry> current;
    while (sessions.step()) {
        const std::string id = sessions.text(0);
        const int64_t updated = sessions.integer(3);
        OpenCodeSessions::Entry &entry = current[id];
        const auto previous = state.byId.find(id);
        if (previous != state.byId.end() && previous->second.updated == updated) {
            entry = previous->second;
            continue;
        }

        AgentConversation conversation;
        conversation.agent = Agent::OpenCode;
        conversation.id = id;
        conversation.directory = sessions.text(1);
        conversation.lastActivity = updated / 1000;
        std::string firstPrompt;
        conversation.messages = readMessages(database, id, firstPrompt);
        const std::string title(base::strings::trimmed(sessions.text(2)));
        conversation.title = title.empty() || isPlaceholderTitle(title) ? firstPrompt : singleLine(title, kTitleLength);
        conversation.foldedTitle = base::strings::utf32ToUtf8(foldForSearch(conversation.title, Punctuation::AsSpace));
        entry.updated = updated;
        entry.conversation = std::make_shared<const AgentConversation>(std::move(conversation));
    }
    state.byId = std::move(current);

    for (const auto &[id, entry] : state.byId) {
        if (entry.conversation && !entry.conversation->messages.empty())
            result.push_back(entry.conversation);
    }
    return result;
}

} // namespace cutefish::shell

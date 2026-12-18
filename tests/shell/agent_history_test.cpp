// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <sys/wait.h>

#include <gtest/gtest.h>
#include <sqlite3.h>
#include <zstd.h>

#include "loop_test_util.h"
#include "shell/quicksearch/agent_conversation.h"
#include "shell/quicksearch/agent_history.h"
#include "shell/quicksearch/agent_opencode.h"
#include "temporary_directory.h"

using namespace cutefish;
using shell::Agent;
using shell::AgentConversation;
using shell::AgentConversations;
using shell::AgentHistory;
using shell::AgentSearchHit;
using shell::ConversationReader;

namespace {

const char kClaudeSession[] =
        R"({"type":"permission-mode","permissionMode":"default","sessionId":"5f0c9d1e-0000-4000-8000-000000000001"})"
        "\n"
        R"({"type":"user","isMeta":true,"message":{"role":"user","content":"<local-command-caveat>Caveat</local-command-caveat>"},"sessionId":"5f0c9d1e-0000-4000-8000-000000000001","cwd":"/home/me/rasbora"})"
        "\n"
        R"({"type":"user","message":{"role":"user","content":"Đóng gói ISO cho Rasbora\n<system-reminder>be brief</system-reminder>"},"sessionId":"5f0c9d1e-0000-4000-8000-000000000001","cwd":"/home/me/rasbora"})"
        "\n"
        R"({"type":"assistant","message":{"role":"assistant","content":[{"type":"thinking","thinking":"secret plan"},{"type":"text","text":"The ISO uses live-build."},{"type":"tool_use","name":"Bash","input":{"command":"ls iso"}}]},"sessionId":"5f0c9d1e-0000-4000-8000-000000000001"})"
        "\n"
        R"({"type":"user","message":{"role":"user","content":[{"type":"tool_result","content":"build.sh config"}]},"sessionId":"5f0c9d1e-0000-4000-8000-000000000001"})"
        "\n"
        R"({"type":"user","isSidechain":true,"message":{"role":"user","content":"a subagent's task"},"sessionId":"5f0c9d1e-0000-4000-8000-000000000001"})"
        "\n"
        R"({"type":"user","message":{"role":"user","content":"<command-name>/model</command-name>"},"sessionId":"5f0c9d1e-0000-4000-8000-000000000001"})"
        "\n"
        R"({"type":"ai-title","aiTitle":"Package the ISO","sessionId":"5f0c9d1e-0000-4000-8000-000000000001"})"
        "\n";

const char kCodexSession[] =
        R"({"timestamp":"2026-12-16T08:00:00.000Z","type":"session_meta","payload":{"id":"0199a1b2-0000-7000-8000-000000000002","cwd":"/home/me/shop","originator":"codex_cli_rs","source":"cli"}})"
        "\n"
        R"({"timestamp":"2026-12-16T08:00:01.000Z","type":"response_item","payload":{"type":"message","role":"user","content":[{"type":"input_text","text":"<environment_context>cwd</environment_context>"}]}})"
        "\n"
        R"({"timestamp":"2026-12-16T08:00:02.000Z","type":"response_item","payload":{"type":"message","role":"user","content":[{"type":"input_text","text":"Fix the checkout total"}]}})"
        "\n"
        R"({"timestamp":"2026-12-16T08:00:02.000Z","type":"event_msg","payload":{"type":"user_message","message":"Fix the checkout total","images":[]}})"
        "\n"
        R"({"timestamp":"2026-12-16T08:00:09.000Z","type":"event_msg","payload":{"type":"agent_message","message":"The total now rounds once, at the end."}})"
        "\n";

std::vector<std::string> texts(const AgentConversation &conversation)
{
    std::vector<std::string> result;
    for (const shell::AgentMessage &message : conversation.messages)
        result.push_back(message.text);
    return result;
}

AgentConversation read(Agent agent, std::string_view lines)
{
    ConversationReader reader(agent);
    while (!lines.empty()) {
        const size_t end = std::min(lines.find('\n'), lines.size());
        reader.readLine(lines.substr(0, end));
        lines.remove_prefix(std::min(end + 1, lines.size()));
    }
    return reader.conversation();
}

std::shared_ptr<const AgentConversation> conversation(std::string title, std::vector<std::string> messages,
                                                      int64_t lastActivity)
{
    ConversationReader reader(Agent::ClaudeCode);
    std::string lines = R"({"type":"custom-title","customTitle":")" + title + "\"}\n";
    for (const std::string &message : messages)
        lines += R"({"type":"assistant","message":{"content":[{"type":"text","text":")" + message + "\"}]}}\n";
    AgentConversation result = read(Agent::ClaudeCode, lines);
    result.lastActivity = lastActivity;
    return std::make_shared<const AgentConversation>(std::move(result));
}

std::vector<std::string> titles(const std::vector<AgentSearchHit> &hits)
{
    std::vector<std::string> result;
    for (const AgentSearchHit &hit : hits)
        result.push_back(hit.conversation->title);
    return result;
}

std::string compressed(std::string_view text)
{
    std::string result(ZSTD_compressBound(text.size()), '\0');
    result.resize(ZSTD_compress(result.data(), result.size(), text.data(), text.size(), 3));
    return result;
}

// OpenCode's tables, with the columns the search reads.
class OpenCodeDatabase
{
public:
    explicit OpenCodeDatabase(const std::string &path)
    {
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        EXPECT_EQ(SQLITE_OK, sqlite3_open(path.c_str(), &m_database));
        run("CREATE TABLE session_v2 (id TEXT PRIMARY KEY, parent_id TEXT, directory TEXT NOT NULL, title TEXT, "
            "time_updated INTEGER NOT NULL, time_archived INTEGER);"
            "CREATE TABLE session_message (id TEXT PRIMARY KEY, session_id TEXT NOT NULL, type TEXT NOT NULL, "
            "seq INTEGER NOT NULL, data TEXT NOT NULL);"
            "CREATE TABLE session_part (message_id TEXT NOT NULL, session_id TEXT NOT NULL, ordinal INTEGER NOT NULL, "
            "type TEXT NOT NULL, data TEXT NOT NULL, PRIMARY KEY (message_id, ordinal));");
    }

    ~OpenCodeDatabase() { sqlite3_close(m_database); }

    void run(const std::string &sql) { EXPECT_EQ(SQLITE_OK, sqlite3_exec(m_database, sql.c_str(), nullptr, nullptr, nullptr)) << sql; }

    void addSession(const std::string &id, const std::string &title, int64_t updated, const std::string &parent = {},
                    bool archived = false)
    {
        run("INSERT INTO session_v2 VALUES ('" + id + "', " + (parent.empty() ? "NULL" : "'" + parent + "'")
            + ", '/home/me/rasbora', '" + title + "', " + std::to_string(updated) + ", " + (archived ? "1" : "NULL") + ")");
    }

    void addUser(const std::string &session, int seq, const std::string &text)
    {
        run("INSERT INTO session_message VALUES ('msg_" + std::to_string(seq) + session + "', '" + session
            + "', 'user', " + std::to_string(seq) + ", '{\"text\":\"" + text + "\",\"files\":[]}')");
    }

    // The parts are of one assistant message; a tool part is not text.
    void addAssistant(const std::string &session, int seq, const std::vector<std::string> &texts)
    {
        const std::string message = "msg_" + std::to_string(seq) + session;
        run("INSERT INTO session_message VALUES ('" + message + "', '" + session + "', 'assistant', "
            + std::to_string(seq) + ", '{\"content\":[]}')");
        int ordinal = 0;
        for (const std::string &text : texts)
            run("INSERT INTO session_part VALUES ('" + message + "', '" + session + "', " + std::to_string(ordinal++)
                + ", 'text', '{\"type\":\"text\",\"text\":\"" + text + "\"}')");
        run("INSERT INTO session_part VALUES ('" + message + "', '" + session + "', " + std::to_string(ordinal)
            + ", 'tool', '{\"type\":\"tool\",\"text\":\"ls output\"}')");
    }

private:
    sqlite3 *m_database = nullptr;
};

class AgentHistoryTest : public testing::Test
{
protected:
    test::TemporaryDirectory home;
    AgentHistory history {{home.filePath("claude"), home.filePath("codex"), home.filePath("opencode"),
                           home.filePath("quicksearch.conf")}};

    void refresh()
    {
        history.refresh();
        ASSERT_TRUE(test::runUntil([this] { return !history.isRefreshing(); }));
    }

    void append(std::string_view name, std::string_view text)
    {
        std::ofstream stream(home.filePath(name), std::ios::binary | std::ios::app);
        stream << text;
    }
};

} // namespace

TEST(AgentConversationReader, KeepsWhatThePersonAndClaudeSaid)
{
    const AgentConversation conversation = read(Agent::ClaudeCode, kClaudeSession);
    EXPECT_EQ("5f0c9d1e-0000-4000-8000-000000000001", conversation.id);
    EXPECT_EQ("/home/me/rasbora", conversation.directory);
    EXPECT_EQ((std::vector<std::string> {"Đóng gói ISO cho Rasbora", "The ISO uses live-build."}),
              texts(conversation));
    EXPECT_EQ("Package the ISO", conversation.title);
}

TEST(AgentConversationReader, PrefersTheTitleThePersonGave)
{
    std::string lines = kClaudeSession;
    lines += R"({"type":"custom-title","customTitle":"Rasbora ISO"})";
    EXPECT_EQ("Rasbora ISO", read(Agent::ClaudeCode, lines).title);
}

TEST(AgentConversationReader, TitlesAnUntitledConversationByItsFirstPrompt)
{
    const AgentConversation conversation = read(Agent::Codex, kCodexSession);
    EXPECT_EQ("Fix the checkout total", conversation.title);
}

TEST(AgentConversationReader, ReadsEachCodexMessageOnce)
{
    const AgentConversation conversation = read(Agent::Codex, kCodexSession);
    EXPECT_EQ("0199a1b2-0000-7000-8000-000000000002", conversation.id);
    EXPECT_EQ("/home/me/shop", conversation.directory);
    EXPECT_EQ((std::vector<std::string> {"Fix the checkout total", "The total now rounds once, at the end."}),
              texts(conversation));
}

TEST(AgentConversationReader, CleansPrompts)
{
    EXPECT_EQ("", shell::claudePromptText("<task-notification>done</task-notification>"));
    EXPECT_EQ("hi", shell::claudePromptText("<system-reminder>x</system-reminder>\nhi"));
    EXPECT_EQ("<div> is a tag", shell::claudePromptText("<div> is a tag"));
    EXPECT_EQ("add tests", shell::codexPromptText("# Context\n\n## My request for Codex:\nadd tests\n"));
    EXPECT_EQ("", shell::codexPromptText("<environment_context>cwd</environment_context>"));
    EXPECT_EQ("a b…", shell::singleLine("  a\n\n b c", 3));
}

TEST(AgentSearch, MatchesWithoutAccentsAtWordStarts)
{
    const AgentConversations conversations = {conversation("Rasbora", {"Đóng gói ISO bằng live-build"}, 1)};
    EXPECT_EQ(1u, shell::searchConversations(conversations, "dong goi", 5).size());
    EXPECT_EQ(1u, shell::searchConversations(conversations, "ISO live", 5).size());
    EXPECT_EQ(1u, shell::searchConversations(conversations, "bang", 5).size());
    EXPECT_TRUE(shell::searchConversations(conversations, "uild", 5).empty());
    EXPECT_TRUE(shell::searchConversations(conversations, "   ", 5).empty());
    EXPECT_TRUE(shell::searchConversations(conversations, "d", 5).empty());
}

TEST(AgentSearch, RanksTitlesThenPhrasesThenTheNewest)
{
    const AgentConversations conversations = {
            conversation("Old words", {"the release notes are written"}, 50),
            conversation("Newest words", {"release the notes"}, 100),
            conversation("Phrase", {"see the release notes"}, 10),
            conversation("Release notes", {}, 1),
    };
    EXPECT_EQ((std::vector<std::string> {"Release notes", "Old words", "Phrase", "Newest words"}),
              titles(shell::searchConversations(conversations, "release notes", 5)));
    EXPECT_EQ(2u, shell::searchConversations(conversations, "release notes", 2).size());
}

TEST(AgentSearch, ExcerptsTheMessageAroundTheMatch)
{
    const AgentConversations conversations = {conversation(
            "Notes", {"Một hai ba bốn năm sáu bảy tám chín mười: Đóng gói ISO bằng live-build ngay hôm nay"}, 1)};
    const std::vector<AgentSearchHit> hits = shell::searchConversations(conversations, "dong goi", 5);
    ASSERT_EQ(1u, hits.size());
    EXPECT_EQ("…sáu bảy tám chín mười: Đóng gói ISO bằng live-build ngay hôm nay", hits[0].excerpt);
    EXPECT_EQ("", shell::searchConversations(conversations, "notes", 5)[0].excerpt);

    const AgentConversations marked = {conversation("Marked", {"## Plan\\n**Build** the `ISO` first"}, 1)};
    const std::vector<AgentSearchHit> markedHits = shell::searchConversations(marked, "build", 5);
    ASSERT_EQ(1u, markedHits.size());
    EXPECT_EQ("Plan Build the ISO first", markedHits[0].excerpt);
}

TEST_F(AgentHistoryTest, ReadsClaudeAndCodexSessions)
{
    ASSERT_TRUE(home.write("claude/projects/-home-me-rasbora/5f0c9d1e-0000-4000-8000-000000000001.jsonl",
                           kClaudeSession));
    ASSERT_TRUE(home.write("codex/sessions/2026/12/16/rollout-2026-12-16T08-00-00-0199a1b2.jsonl", kCodexSession));
    refresh();
    ASSERT_EQ(2u, history.conversations().size());
    EXPECT_TRUE(history.isEnabled());
}

TEST_F(AgentHistoryTest, ReadsCompressedCodexSessions)
{
    ASSERT_TRUE(home.write("codex/archived_sessions/rollout-2026-12-01T08-00-00-0199a1b2.jsonl.zst",
                           compressed(kCodexSession)));
    refresh();
    ASSERT_EQ(1u, history.conversations().size());
    EXPECT_EQ(Agent::Codex, history.conversations()[0]->agent);
    EXPECT_EQ(2u, history.conversations()[0]->messages.size());
}

TEST_F(AgentHistoryTest, ReadsWhatIsAppended)
{
    const std::string name = "claude/projects/-home-me-rasbora/5f0c9d1e-0000-4000-8000-000000000001.jsonl";
    ASSERT_TRUE(home.write(name, kClaudeSession));
    refresh();
    int changes = 0;
    base::Subscription subscription = history.changed.connect([&changes] { ++changes; });

    // Half a line waits for the rest.
    append(name, R"({"type":"assistant","message":{"content":[{"type":"text","text":"Built)");
    refresh();
    EXPECT_EQ(2u, history.conversations()[0]->messages.size());
    append(name, " it.\"}]}}\n");
    refresh();
    EXPECT_EQ(1, changes);
    EXPECT_EQ("Built it.", history.conversations()[0]->messages.back().text);

    refresh();
    EXPECT_EQ(1, changes);
}

TEST_F(AgentHistoryTest, KeepsNothingWhenTurnedOff)
{
    ASSERT_TRUE(home.write("claude/projects/p/5f0c9d1e-0000-4000-8000-000000000001.jsonl", kClaudeSession));
    refresh();
    ASSERT_EQ(1u, history.conversations().size());

    ASSERT_TRUE(home.write("quicksearch.conf", "[AgentConversations]\nEnabled=false\n"));
    refresh();
    EXPECT_FALSE(history.isEnabled());
    EXPECT_TRUE(history.conversations().empty());
}

TEST_F(AgentHistoryTest, SearchesInTheBackground)
{
    ASSERT_TRUE(home.write("claude/projects/p/5f0c9d1e-0000-4000-8000-000000000001.jsonl", kClaudeSession));
    refresh();
    std::vector<AgentSearchHit> hits;
    bool answered = false;
    base::Job job = history.search("live build", 5, [&](std::vector<AgentSearchHit> found) {
        hits = std::move(found);
        answered = true;
    });
    ASSERT_TRUE(test::runUntil([&answered] { return answered; }));
    ASSERT_EQ(1u, hits.size());
    EXPECT_EQ("The ISO uses live-build.", hits[0].excerpt);
}

TEST_F(AgentHistoryTest, ReadsOpenCodeSessions)
{
    OpenCodeDatabase database(home.filePath("opencode/opencode.db"));
    database.addSession("ses_aaa111", "Zebra crossing indexer", 1797563121258);
    database.addUser("ses_aaa111", 1, "Please find the zebra bug");
    database.addAssistant("ses_aaa111", 2, {"Checked the parser.", "The bug is in the tokenizer."});
    database.addSession("ses_bbb222", "New session - 2026-12-18T03:00:00.000Z", 1797563000000);
    database.addUser("ses_bbb222", 1, "Rename the Dock icons");
    // A subagent's session, an archived one and one nobody wrote in.
    database.addSession("ses_ccc333", "Subagent", 1797563100000, "ses_aaa111");
    database.addUser("ses_ccc333", 1, "subagent task");
    database.addSession("ses_ddd444", "Archived", 1797563100000, {}, true);
    database.addUser("ses_ddd444", 1, "old work");
    database.addSession("ses_eee555", "Empty", 1797563100000);
    refresh();

    ASSERT_EQ(2u, history.conversations().size());
    const AgentConversation &newest = *history.conversations()[0];
    EXPECT_EQ(Agent::OpenCode, newest.agent);
    EXPECT_EQ("ses_aaa111", newest.id);
    EXPECT_EQ("Zebra crossing indexer", newest.title);
    EXPECT_EQ("/home/me/rasbora", newest.directory);
    EXPECT_EQ(1797563121, newest.lastActivity);
    EXPECT_EQ((std::vector<std::string> {"Please find the zebra bug",
                                         "Checked the parser.\nThe bug is in the tokenizer."}),
              texts(newest));
    // A session without a title of its own takes its first prompt.
    EXPECT_EQ("Rename the Dock icons", history.conversations()[1]->title);

    std::vector<AgentSearchHit> hits;
    bool answered = false;
    base::Job job = history.search("tokenizer", 5, [&](std::vector<AgentSearchHit> found) {
        hits = std::move(found);
        answered = true;
    });
    ASSERT_TRUE(test::runUntil([&answered] { return answered; }));
    ASSERT_EQ(1u, hits.size());
    EXPECT_EQ("ses_aaa111", hits[0].conversation->id);
}

TEST_F(AgentHistoryTest, ReadsAgainOnlyTheOpenCodeSessionsThatChanged)
{
    OpenCodeDatabase database(home.filePath("opencode/opencode.db"));
    database.addSession("ses_aaa111", "First", 1000000);
    database.addUser("ses_aaa111", 1, "one");
    database.addSession("ses_bbb222", "Second", 2000000);
    database.addUser("ses_bbb222", 1, "two");
    refresh();
    ASSERT_EQ(2u, history.conversations().size());
    const AgentConversation *second = history.conversations()[0].get();
    int changes = 0;
    base::Subscription subscription = history.changed.connect([&changes] { ++changes; });

    refresh();
    EXPECT_EQ(0, changes);
    EXPECT_EQ(second, history.conversations()[0].get());

    database.addAssistant("ses_aaa111", 2, {"done"});
    database.run("UPDATE session_v2 SET time_updated = 3000000 WHERE id = 'ses_aaa111'");
    refresh();
    EXPECT_EQ(1, changes);
    EXPECT_EQ("ses_aaa111", history.conversations()[0]->id);
    EXPECT_EQ(2u, history.conversations()[0]->messages.size());

    database.run("DELETE FROM session_v2 WHERE id = 'ses_bbb222'");
    refresh();
    EXPECT_EQ(1u, history.conversations().size());
}

TEST_F(AgentHistoryTest, IgnoresAMissingOrUnknownOpenCodeDatabase)
{
    refresh();
    EXPECT_TRUE(history.conversations().empty());

    {
        OpenCodeDatabase database(home.filePath("opencode/opencode.db"));
        database.run("DROP TABLE session_v2");
        database.run("CREATE TABLE session (id TEXT)");
    }
    refresh();
    EXPECT_TRUE(history.conversations().empty());
}

TEST(AgentOpenCode, RecognisesItsSessionIds)
{
    EXPECT_TRUE(shell::isOpenCodeSessionId("ses_d78e38358ffearZxVuUf8PcVlV"));
    EXPECT_FALSE(shell::isOpenCodeSessionId("ses_"));
    EXPECT_FALSE(shell::isOpenCodeSessionId("d78e38358ffe"));
    EXPECT_FALSE(shell::isOpenCodeSessionId("ses_a; rm -rf ~"));
    EXPECT_FALSE(shell::isOpenCodeSessionId("ses_a b"));
}

namespace {

// Runs the command with stdin given and returns what it printed and its exit status.
std::pair<std::string, int> run(const std::vector<std::string> &command, const std::string &input)
{
    std::string line;
    for (const std::string &argument : command) {
        std::string quoted = "'";
        for (char c : argument)
            quoted += c == '\'' ? std::string("'\\''") : std::string(1, c);
        line += quoted + "' ";
    }
    line = "printf '" + input + "' | " + line + "2>&1";
    FILE *pipe = popen(line.c_str(), "r");
    std::string output;
    char buffer[256];
    while (pipe && fgets(buffer, sizeof buffer, pipe))
        output += buffer;
    const int status = pipe ? pclose(pipe) : -1;
    return {output, WIFEXITED(status) ? WEXITSTATUS(status) : -1};
}

} // namespace

TEST(AgentResume, RunsEachAgentThroughTheLoginShell)
{
    const auto claude = shell::resumeCommand(Agent::ClaudeCode, "0a1b2c3d-0000-4000-8000-00000000abcd", "/bin/bash",
                                             "failed");
    ASSERT_EQ(claude.size(), 7u);
    EXPECT_EQ(claude[0], "/bin/sh");
    EXPECT_EQ(claude[4], "/bin/bash");
    EXPECT_EQ(claude[5], "claude --resume 0a1b2c3d-0000-4000-8000-00000000abcd");
    EXPECT_EQ(claude[6], "failed");
    EXPECT_EQ(shell::resumeCommand(Agent::Codex, "0a1b2c3d", "/bin/zsh", "failed")[5], "codex resume 0a1b2c3d");
    EXPECT_EQ(shell::resumeCommand(Agent::OpenCode, "ses_3f2a9cDe", "/bin/zsh", "failed")[5],
              "opencode --session ses_3f2a9cDe");
}

TEST(AgentResume, RefusesIdsThatCouldRunSomethingElse)
{
    EXPECT_TRUE(shell::resumeCommand(Agent::ClaudeCode, "", "/bin/bash", "failed").empty());
    EXPECT_TRUE(shell::resumeCommand(Agent::ClaudeCode, "abc; rm -rf ~", "/bin/bash", "failed").empty());
    EXPECT_TRUE(shell::resumeCommand(Agent::Codex, "$(id)", "/bin/bash", "failed").empty());
    EXPECT_TRUE(shell::resumeCommand(Agent::OpenCode, "ses_a b", "/bin/bash", "failed").empty());
}

TEST(AgentResume, AFailedResumeWaitsWithItsMessageAndASuccessfulOneDoesNot)
{
    // /bin/sh stands in for the login shell, and `true` and `false` for the agent.
    auto command = shell::resumeCommand(Agent::Codex, "0a1b", "/bin/sh", "Could not resume");
    ASSERT_FALSE(command.empty());

    command[5] = "echo agent output; false";
    const auto [failed, failedStatus] = run(command, "\\n");
    EXPECT_NE(failed.find("agent output"), std::string::npos);
    EXPECT_NE(failed.find("Could not resume"), std::string::npos);
    EXPECT_EQ(failedStatus, 0);

    command[5] = "echo agent output; true";
    const auto [succeeded, succeededStatus] = run(command, "");
    EXPECT_EQ(succeeded.find("Could not resume"), std::string::npos);
    EXPECT_EQ(succeededStatus, 0);
}

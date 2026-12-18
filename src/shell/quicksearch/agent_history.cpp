// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/agent_history.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <utility>

#include <zstd.h>

#include "base/file.h"
#include "base/logging.h"
#include "base/paths.h"
#include "base/settings.h"
#include "shell/quicksearch/agent_opencode.h"

namespace fs = std::filesystem;

namespace cutefish::shell {

static const base::LogCategory cfQuickSearch("cutefish.shell.quicksearch");

namespace {

// A compressed history file that grows past this is not read.
constexpr size_t kMaxDecompressedSize = size_t(512) << 20;

bool endsWith(const std::string &text, std::string_view suffix)
{
    return text.size() >= suffix.size() && std::string_view(text).substr(text.size() - suffix.size()) == suffix;
}

std::optional<std::string> decompress(const std::string &path)
{
    const std::optional<std::string> compressed = base::file::read(path);
    if (!compressed)
        return std::nullopt;
    ZSTD_DStream *stream = ZSTD_createDStream();
    if (!stream)
        return std::nullopt;
    ZSTD_initDStream(stream);
    std::string result;
    std::string buffer(ZSTD_DStreamOutSize(), '\0');
    ZSTD_inBuffer input {compressed->data(), compressed->size(), 0};
    bool failed = false;
    while (input.pos < input.size) {
        ZSTD_outBuffer output {buffer.data(), buffer.size(), 0};
        const size_t status = ZSTD_decompressStream(stream, &output, &input);
        if (ZSTD_isError(status) || result.size() + output.pos > kMaxDecompressedSize) {
            failed = true;
            break;
        }
        result.append(buffer.data(), output.pos);
    }
    ZSTD_freeDStream(stream);
    if (failed) {
        CF_WARNING(cfQuickSearch) << "Cannot decompress" << path;
        return std::nullopt;
    }
    return result;
}

// Hands the complete lines to the reader; returns how much was used.
size_t readLines(std::string_view text, ConversationReader &reader)
{
    size_t used = 0;
    for (;;) {
        const size_t end = text.find('\n', used);
        if (end == std::string_view::npos)
            return used;
        if (end > used)
            reader.readLine(text.substr(used, end - used));
        used = end + 1;
    }
}

struct FoundFile {
    Agent agent;
    std::string path;
};

void findClaude(const std::string &directory, std::vector<FoundFile> &found)
{
    std::error_code error;
    for (const fs::directory_entry &project : fs::directory_iterator(directory + "/projects", error)) {
        if (!project.is_directory(error))
            continue;
        for (const fs::directory_entry &file : fs::directory_iterator(project.path(), error)) {
            if (file.is_regular_file(error) && file.path().extension() == ".jsonl")
                found.push_back({Agent::ClaudeCode, file.path().string()});
        }
    }
}

void findCodex(const std::string &directory, std::vector<FoundFile> &found)
{
    for (const char *subdirectory : {"/sessions", "/archived_sessions"}) {
        std::error_code error;
        fs::recursive_directory_iterator files(directory + subdirectory,
                                               fs::directory_options::skip_permission_denied, error);
        for (const fs::directory_entry &file : files) {
            const std::string name = file.path().filename().string();
            if (file.is_regular_file(error) && name.starts_with("rollout-")
                && (endsWith(name, ".jsonl") || endsWith(name, ".jsonl.zst")))
                found.push_back({Agent::Codex, file.path().string()});
        }
    }
}

} // namespace

struct AgentHistory::Files {
    struct File {
        uintmax_t size = 0;
        fs::file_time_type modified;
        // Through the last complete line.
        size_t used = 0;
        std::unique_ptr<ConversationReader> reader;
        std::shared_ptr<const AgentConversation> conversation;
    };

    std::map<std::string, File> byPath;
    OpenCodeSessions opencode;

    void update(const FoundFile &found, File &file);
};

struct AgentHistory::Refreshed {
    bool enabled = true;
    bool changed = false;
    std::shared_ptr<const AgentConversations> conversations;
};

void AgentHistory::Files::update(const FoundFile &found, File &file)
{
    std::error_code error;
    const uintmax_t size = fs::file_size(found.path, error);
    const fs::file_time_type modified = fs::last_write_time(found.path, error);
    if (error || (file.reader && size == file.size && modified == file.modified))
        return;

    const bool compressed = endsWith(found.path, ".zst");
    // A file that shrank was written anew, and a compressed one is read whole.
    const bool anew = !file.reader || compressed || size < file.used;
    if (anew) {
        file.reader = std::make_unique<ConversationReader>(found.agent);
        file.used = 0;
    }
    file.size = size;
    file.modified = modified;

    std::optional<std::string> text;
    if (compressed) {
        text = decompress(found.path);
    } else {
        std::ifstream stream(found.path, std::ios::binary);
        stream.seekg(std::streamoff(file.used));
        text.emplace(size_t(size - file.used), '\0');
        stream.read(text->data(), std::streamsize(text->size()));
        text->resize(size_t(stream.gcount()));
    }
    if (!text)
        return;
    const size_t used = readLines(*text, *file.reader);
    file.used += used;
    if (compressed && !text->empty() && text->back() != '\n')
        file.reader->readLine(std::string_view(*text).substr(text->rfind('\n') + 1));
    else if (used == 0 && !anew)
        return;

    AgentConversation conversation = file.reader->conversation();
    if (conversation.id.empty())
        conversation.id = fs::path(found.path).stem().string();
    conversation.lastActivity =
            std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::clock_cast<std::chrono::system_clock>(modified).time_since_epoch())
                    .count();
    file.conversation = std::make_shared<const AgentConversation>(std::move(conversation));
}

AgentHistoryPaths AgentHistoryPaths::defaults()
{
    const std::string home = base::paths::home();
    return {home + "/.claude", home + "/.codex", base::paths::dataHome() + "/opencode",
            base::paths::cutefishConfig("quicksearch")};
}

AgentHistory::AgentHistory(AgentHistoryPaths paths)
    : m_paths(std::move(paths))
    , m_files(std::make_shared<Files>())
    , m_conversations(std::make_shared<const AgentConversations>())
{
}

AgentHistory::~AgentHistory() = default;

void AgentHistory::refresh()
{
    if (m_refresh.isPending()) {
        m_refreshAgain = true;
        return;
    }
    m_refresh = base::ThreadPool::global().run(
            [paths = m_paths, files = m_files, previous = m_conversations] {
                Refreshed refreshed;
                refreshed.enabled = base::Settings(paths.settings).boolValue(kEnabledKey, true);
                if (!refreshed.enabled) {
                    files->byPath.clear();
                    files->opencode = {};
                    refreshed.changed = !previous->empty();
                    refreshed.conversations = std::make_shared<const AgentConversations>();
                    return refreshed;
                }

                std::vector<FoundFile> found;
                findClaude(paths.claude, found);
                findCodex(paths.codex, found);
                std::map<std::string, Files::File> byPath;
                for (const FoundFile &file : found) {
                    auto existing = files->byPath.find(file.path);
                    Files::File &entry = byPath[file.path];
                    if (existing != files->byPath.end())
                        entry = std::move(existing->second);
                    files->update(file, entry);
                }
                files->byPath = std::move(byPath);
                const std::vector<std::shared_ptr<const AgentConversation>> opencode =
                        readOpenCodeSessions(paths.opencode + "/opencode.db", files->opencode);

                // A Codex session compressed meanwhile is found under both names.
                std::map<std::pair<Agent, std::string>, std::shared_ptr<const AgentConversation>> byId;
                for (const auto &[path, file] : files->byPath) {
                    const std::shared_ptr<const AgentConversation> &conversation = file.conversation;
                    if (!conversation || conversation->messages.empty())
                        continue;
                    auto &kept = byId[{conversation->agent, conversation->id}];
                    if (!kept || kept->lastActivity < conversation->lastActivity)
                        kept = conversation;
                }
                for (const std::shared_ptr<const AgentConversation> &conversation : opencode)
                    byId[{conversation->agent, conversation->id}] = conversation;
                auto conversations = std::make_shared<AgentConversations>();
                for (auto &[id, conversation] : byId)
                    conversations->push_back(std::move(conversation));
                std::stable_sort(conversations->begin(), conversations->end(),
                                 [](const auto &a, const auto &b) { return a->lastActivity > b->lastActivity; });
                refreshed.changed = *conversations != *previous;
                refreshed.conversations = std::move(conversations);
                return refreshed;
            },
            [this](Refreshed refreshed) { finishRefresh(std::move(refreshed)); });
}

void AgentHistory::finishRefresh(Refreshed refreshed)
{
    const bool changed = refreshed.changed || refreshed.enabled != m_enabled;
    m_enabled = refreshed.enabled;
    m_conversations = std::move(refreshed.conversations);
    if (m_refreshAgain) {
        m_refreshAgain = false;
        refresh();
    }
    if (changed)
        this->changed();
}

base::Job AgentHistory::search(std::string query, size_t limit,
                               std::function<void(std::vector<AgentSearchHit> hits)> done) const
{
    return base::ThreadPool::global().run(
            [conversations = m_conversations, query = std::move(query), limit] {
                return searchConversations(*conversations, query, limit);
            },
            std::move(done));
}

} // namespace cutefish::shell

// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/agent_conversation.h"

#include <array>
#include <optional>

#include "base/json.h"
#include "base/strings.h"
#include "shell/quicksearch/search_text.h"

namespace cutefish::shell {

namespace {

constexpr size_t kTitleLength = 120;

// Prompts Claude Code writes itself, by their opening tag.
constexpr std::array<std::string_view, 16> kClaudeGeneratedTags = {
        "agent-message",
        "artifact-content-authored-by-others",
        "artifact-view-context",
        "bash-input",
        "bash-stderr",
        "bash-stdout",
        "command-args",
        "command-message",
        "command-name",
        "local-command-caveat",
        "local-command-stderr",
        "local-command-stdout",
        "persisted-output",
        "scheduled-task",
        "system-reminder",
        "task-notification",
};

// codex-rs/protocol: USER_MESSAGE_BEGIN, and the tags of the context it adds.
constexpr std::string_view kCodexRequestBegin = "## My request for Codex:";
constexpr std::array<std::string_view, 2> kCodexContextTags = {
        "<environment_context>",
        "<user_instructions>",
};

bool contains(std::string_view text, std::string_view part)
{
    return text.find(part) != std::string_view::npos;
}

std::string openingTag(std::string_view text)
{
    if (!text.starts_with('<'))
        return {};
    size_t end = 1;
    while (end < text.size() && ((text[end] >= 'a' && text[end] <= 'z') || text[end] == '-'))
        ++end;
    return std::string(text.substr(1, end - 1));
}

std::string withoutReminders(std::string_view text)
{
    static constexpr std::string_view open = "<system-reminder>";
    static constexpr std::string_view close = "</system-reminder>";
    std::string result;
    for (;;) {
        const size_t start = text.find(open);
        if (start == std::string_view::npos)
            break;
        const size_t end = text.find(close, start);
        if (end == std::string_view::npos)
            break;
        result += text.substr(0, start);
        text.remove_prefix(end + close.size());
    }
    result += text;
    return result;
}

std::optional<base::json::Value> parseObject(std::string_view line)
{
    std::optional<base::json::Value> value = base::json::Value::parse(line);
    if (!value || !value->isObject())
        return std::nullopt;
    return value;
}

} // namespace

std::string claudePromptText(std::string_view text)
{
    const std::string cleaned = withoutReminders(text);
    const std::string_view trimmed = base::strings::trimmed(cleaned);
    const std::string tag = openingTag(trimmed);
    for (std::string_view generated : kClaudeGeneratedTags) {
        if (tag == generated)
            return {};
    }
    return std::string(trimmed);
}

std::string codexPromptText(std::string_view text)
{
    const size_t begin = text.find(kCodexRequestBegin);
    if (begin != std::string_view::npos)
        text.remove_prefix(begin + kCodexRequestBegin.size());
    text = base::strings::trimmed(text);
    for (std::string_view tag : kCodexContextTags) {
        if (text.starts_with(tag))
            return {};
    }
    return std::string(text);
}

std::string singleLine(std::string_view text, size_t maxCharacters)
{
    std::u32string line;
    bool space = false;
    for (char32_t c : base::strings::utf8ToUtf32(text)) {
        if (c == U' ' || c == U'\n' || c == U'\t' || c == U'\r') {
            space = !line.empty();
            continue;
        }
        if (line.size() >= maxCharacters) {
            line += U'…';
            break;
        }
        if (space)
            line += U' ';
        space = false;
        line += c;
    }
    return base::strings::utf32ToUtf8(line);
}

std::string agentName(Agent agent)
{
    switch (agent) {
    case Agent::ClaudeCode:
        return "Claude Code";
    case Agent::Codex:
        return "Codex";
    case Agent::OpenCode:
        return "OpenCode";
    }
    return {};
}

AgentMessage agentMessage(std::string text)
{
    std::string folded = base::strings::utf32ToUtf8(foldForSearch(text, Punctuation::AsSpace));
    return {std::move(text), std::move(folded)};
}

ConversationReader::ConversationReader(Agent agent)
{
    m_conversation.agent = agent;
}

void ConversationReader::readLine(std::string_view line)
{
    if (m_conversation.agent == Agent::ClaudeCode)
        readClaudeLine(line);
    else if (m_conversation.agent == Agent::Codex)
        readCodexLine(line);
}

void ConversationReader::readClaudeLine(std::string_view line)
{
    // Tool output is most of a history file and none of the conversation, so
    // a line is looked at before it is parsed.
    if (contains(line, "\"type\":\"tool_result\""))
        return;
    if (!contains(line, "\"type\":\"user\"") && !contains(line, "\"type\":\"assistant\"")
        && !contains(line, "\"type\":\"custom-title\"") && !contains(line, "\"type\":\"ai-title\""))
        return;
    const std::optional<base::json::Value> value = parseObject(line);
    if (!value)
        return;
    const std::string type = (*value)["type"].toString();
    if (type == "custom-title") {
        m_customTitle = singleLine((*value)["customTitle"].toString(), kTitleLength);
        return;
    }
    if (type == "ai-title") {
        m_generatedTitle = singleLine((*value)["aiTitle"].toString(), kTitleLength);
        return;
    }
    if (type != "user" && type != "assistant")
        return;
    // A subagent's own exchange, and what the program adds or summarises.
    if ((*value)["isSidechain"].toBool() || (*value)["isMeta"].toBool() || (*value)["isCompactSummary"].toBool())
        return;
    if (m_conversation.id.empty())
        m_conversation.id = (*value)["sessionId"].toString();
    if (m_conversation.directory.empty())
        m_conversation.directory = (*value)["cwd"].toString();

    const bool fromPerson = type == "user";
    const base::json::Value &content = (*value)["message"]["content"];
    std::vector<std::string> texts;
    if (content.isString()) {
        texts.push_back(content.toString());
    } else if (content.isArray()) {
        for (const base::json::Value &block : content.toArray()) {
            if (block["type"].toString() == "text")
                texts.push_back(block["text"].toString());
        }
    }
    for (const std::string &text : texts)
        addMessage(fromPerson ? claudePromptText(text) : std::string(base::strings::trimmed(text)), fromPerson);
}

void ConversationReader::readCodexLine(std::string_view line)
{
    if (!contains(line, "\"type\":\"session_meta\"") && !contains(line, "\"type\":\"user_message\"")
        && !contains(line, "\"type\":\"agent_message\"") && !contains(line, "\"type\":\"item_completed\""))
        return;
    const std::optional<base::json::Value> value = parseObject(line);
    if (!value)
        return;
    const std::string type = (*value)["type"].toString();
    const base::json::Value &payload = (*value)["payload"];
    if (type == "session_meta") {
        if (m_conversation.id.empty())
            m_conversation.id = payload["id"].toString();
        if (m_conversation.directory.empty())
            m_conversation.directory = payload["cwd"].toString();
        return;
    }
    // Each message is also in a response_item, with the context Codex adds;
    // the event has only what was said.
    if (type != "event_msg")
        return;
    const std::string kind = payload["type"].toString();
    if (kind == "user_message" || kind == "agent_message") {
        if (m_codexEvents == CodexEvents::Items)
            return;
        m_codexEvents = CodexEvents::Messages;
        if (kind == "user_message")
            addMessage(codexPromptText(payload["message"].toString()), true);
        else
            addMessage(std::string(base::strings::trimmed(payload["message"].toString())), false);
        return;
    }
    // Codex 0.179 and later.
    if (kind != "item_completed")
        return;
    const base::json::Value &item = payload["item"];
    const std::string itemType = item["type"].toString();
    if (itemType != "UserMessage" && itemType != "AgentMessage")
        return;
    if (m_codexEvents == CodexEvents::Messages)
        return;
    m_codexEvents = CodexEvents::Items;
    std::string text;
    const base::json::Value &content = item["content"];
    if (content.isArray()) {
        for (const base::json::Value &part : content.toArray()) {
            const std::string partText = part["text"].toString();
            if (partText.empty())
                continue;
            if (!text.empty())
                text += '\n';
            text += partText;
        }
    }
    if (itemType == "UserMessage")
        addMessage(codexPromptText(text), true);
    else
        addMessage(std::string(base::strings::trimmed(text)), false);
}

void ConversationReader::addMessage(std::string text, bool fromPerson)
{
    if (text.empty())
        return;
    if (fromPerson && m_firstPrompt.empty())
        m_firstPrompt = singleLine(text, kTitleLength);
    m_conversation.messages.push_back(agentMessage(std::move(text)));
}

const AgentConversation &ConversationReader::conversation()
{
    std::string title = !m_customTitle.empty()      ? m_customTitle
                        : !m_generatedTitle.empty() ? m_generatedTitle
                                                    : m_firstPrompt;
    if (title != m_conversation.title) {
        m_conversation.foldedTitle = base::strings::utf32ToUtf8(foldForSearch(title, Punctuation::AsSpace));
        m_conversation.title = std::move(title);
    }
    return m_conversation;
}

} // namespace cutefish::shell

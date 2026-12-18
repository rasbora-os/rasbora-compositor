// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_AGENT_CONVERSATION_H_
#define CUTEFISH_SHELL_QUICKSEARCH_AGENT_CONVERSATION_H_

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace cutefish::shell {

enum class Agent {
    ClaudeCode,
    Codex,
    OpenCode,
};

struct AgentMessage {
    std::string text;
    // foldForSearch() with punctuation as spaces, in UTF-8.
    std::string folded;
};

// The agent as its program is called.
std::string agentName(Agent agent);

// What a terminal runs to resume the session `id`: the agent through the
// person's login shell, which finds it on their path, then `failure` and a wait
// for Enter when it ends with an error, so the window does not just vanish.
// Empty for an id the agent would not have written.
std::vector<std::string> resumeCommand(Agent agent, const std::string &id, const std::string &shell,
                                       const std::string &failure);

// A message with its folded text for the search.
AgentMessage agentMessage(std::string text);

// One session of a coding agent, as its own history file records it.
struct AgentConversation {
    Agent agent = Agent::ClaudeCode;
    std::string id;
    // Where the session ran, and where it resumes.
    std::string directory;
    std::string title;
    std::string foldedTitle;
    // Seconds since the epoch.
    int64_t lastActivity = 0;
    // What the person asked and what the agent answered, in order; tool calls,
    // their output and text the agent's program adds are left out.
    std::vector<AgentMessage> messages;
};

// Builds a conversation from the lines of its history file, as they are
// appended.
class ConversationReader
{
public:
    explicit ConversationReader(Agent agent);

    // A line of Claude Code's projects/<project>/<session>.jsonl or of
    // Codex's sessions/.../rollout-<time>-<id>.jsonl; others are ignored, and
    // so is every line for OpenCode, which keeps its sessions in a database.
    void readLine(std::string_view line);

    // With the title chosen from what was read so far.
    const AgentConversation &conversation();

private:
    void readClaudeLine(std::string_view line);
    void readCodexLine(std::string_view line);
    void addMessage(std::string text, bool fromPerson);

    AgentConversation m_conversation;
    // Claude Code keeps the newest of each in the file.
    std::string m_customTitle;
    std::string m_generatedTitle;
    std::string m_firstPrompt;
};

// The person's own words in a Claude Code prompt: without the reminders the
// program adds, and empty when the whole prompt is one it wrote, such as a
// command's output.
std::string claudePromptText(std::string_view text);

// The person's own words in a Codex user message, after the context Codex
// puts before them; empty for a message that is only context.
std::string codexPromptText(std::string_view text);

// On one line, without runs of white space, cut to about `maxCharacters`.
std::string singleLine(std::string_view text, size_t maxCharacters);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_AGENT_CONVERSATION_H_

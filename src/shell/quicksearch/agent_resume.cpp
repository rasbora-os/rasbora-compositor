// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/agent_resume.h"

#include <algorithm>

#include <unistd.h>

namespace cutefish::shell {

std::string agentAppId(Agent agent)
{
    switch (agent) {
    case Agent::ClaudeCode:
        return "com.anthropic.Claude";
    case Agent::Codex:
        return "chatgpt";
    case Agent::OpenCode:
        return "ai.opencode.desktop";
    }
    return {};
}

std::string agentAppLink(Agent agent, const std::string &id)
{
    switch (agent) {
    case Agent::ClaudeCode:
        return "claude://resume?session=" + id;
    case Agent::Codex:
        return "codex://threads/" + id;
    case Agent::OpenCode:
        return "opencode://session/" + id;
    }
    return {};
}

std::vector<std::string> agentCommandPaths(Agent agent, const std::string &home)
{
    switch (agent) {
    case Agent::ClaudeCode:
        return {home + "/.local/bin/claude", "/usr/local/bin/claude", "/usr/bin/claude"};
    case Agent::Codex:
        return {home + "/.local/bin/codex", "/usr/local/bin/codex", "/usr/bin/codex"};
    case Agent::OpenCode:
        // OpenCode's own installer puts it in ~/.opencode/bin.
        return {home + "/.opencode/bin/opencode", home + "/.local/bin/opencode", "/usr/local/bin/opencode",
                "/usr/bin/opencode"};
    }
    return {};
}

bool hasAgentCommand(Agent agent, const std::string &home)
{
    const std::vector<std::string> paths = agentCommandPaths(agent, home);
    return std::any_of(paths.begin(), paths.end(),
                       [](const std::string &path) { return access(path.c_str(), X_OK) == 0; });
}

std::string resumeTargetKey(Agent agent)
{
    switch (agent) {
    case Agent::ClaudeCode:
        return "AgentConversations/ClaudeCodeOpensIn";
    case Agent::Codex:
        return "AgentConversations/CodexOpensIn";
    case Agent::OpenCode:
        return "AgentConversations/OpenCodeOpensIn";
    }
    return {};
}

std::string_view resumeTargetName(ResumeTarget target)
{
    switch (target) {
    case ResumeTarget::App:
        return "app";
    case ResumeTarget::Terminal:
        return "terminal";
    case ResumeTarget::Ask:
        return "ask";
    }
    return {};
}

ResumeTarget resumeTarget(bool hasApp, bool hasCommand, std::string_view remembered)
{
    if (!hasApp)
        return ResumeTarget::Terminal;
    if (!hasCommand)
        return ResumeTarget::App;
    if (remembered == resumeTargetName(ResumeTarget::Terminal))
        return ResumeTarget::Terminal;
    if (remembered == resumeTargetName(ResumeTarget::Ask))
        return ResumeTarget::Ask;
    return ResumeTarget::App;
}

} // namespace cutefish::shell

// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_AGENT_RESUME_H_
#define CUTEFISH_SHELL_QUICKSEARCH_AGENT_RESUME_H_

#include <string>
#include <string_view>
#include <vector>

#include "shell/quicksearch/agent_conversation.h"

namespace cutefish::shell {

// Where a conversation reopens: in the agent's desktop app, or in a
// terminal running its command, or ask which.
enum class ResumeTarget {
    App,
    Terminal,
    Ask,
};

// The desktop app that opens the agent's conversations: Claude Desktop,
// ChatGPT for Codex, and OpenCode Desktop.
std::string agentAppId(Agent agent);

// The app's link to one conversation.
std::string agentAppLink(Agent agent, const std::string &id);

// Where the agent's command is installed, the home folder's first.
std::vector<std::string> agentCommandPaths(Agent agent, const std::string &home);

bool hasAgentCommand(Agent agent, const std::string &home);

// The key in the Quick Search settings that remembers the agent's choice.
std::string resumeTargetKey(Agent agent);

// "app", "terminal" or "ask", as the settings keep it.
std::string_view resumeTargetName(ResumeTarget target);

// The one there is; when both are, the one the settings name, else the app.
ResumeTarget resumeTarget(bool hasApp, bool hasCommand, std::string_view remembered);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_AGENT_RESUME_H_

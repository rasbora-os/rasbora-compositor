// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_AGENT_RESUME_H_
#define CUTEFISH_SHELL_QUICKSEARCH_AGENT_RESUME_H_

#include <string>
#include <vector>

namespace cutefish::shell {

inline constexpr const char *kClaudeDesktopId = "com.anthropic.Claude";

// Where Claude Code's installers put claude: its own installer under the home
// folder, its Debian package and npm under /usr.
std::vector<std::string> claudeCodePaths(const std::string &home);

bool hasClaudeCode(const std::string &home);

// Claude Desktop takes a Claude Code session in by this link and shows it, as
// its own claude.desktop handler does.
std::string claudeDesktopResumeLink(const std::string &sessionId);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_AGENT_RESUME_H_

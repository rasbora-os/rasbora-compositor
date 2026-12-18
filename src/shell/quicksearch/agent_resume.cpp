// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/agent_resume.h"

#include <algorithm>

#include <unistd.h>

namespace cutefish::shell {

std::vector<std::string> claudeCodePaths(const std::string &home)
{
    return {home + "/.local/bin/claude", "/usr/local/bin/claude", "/usr/bin/claude"};
}

bool hasClaudeCode(const std::string &home)
{
    const std::vector<std::string> paths = claudeCodePaths(home);
    return std::any_of(paths.begin(), paths.end(),
                       [](const std::string &path) { return access(path.c_str(), X_OK) == 0; });
}

std::string claudeDesktopResumeLink(const std::string &sessionId)
{
    return "claude://resume?session=" + sessionId;
}

} // namespace cutefish::shell

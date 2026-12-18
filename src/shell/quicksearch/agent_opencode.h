// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_AGENT_OPENCODE_H_
#define CUTEFISH_SHELL_QUICKSEARCH_AGENT_OPENCODE_H_

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "shell/quicksearch/agent_conversation.h"

namespace cutefish::shell {

// What was read of OpenCode's sessions, kept between reads so that only the
// sessions that changed are read again.
struct OpenCodeSessions {
    struct Entry {
        // Milliseconds since the epoch, as the database has it.
        int64_t updated = 0;
        std::shared_ptr<const AgentConversation> conversation;
    };

    std::map<std::string, Entry> byId;
};

// The sessions of the database OpenCode keeps in its data directory, without
// the sessions of subagents and the archived ones. Empty when the database is
// missing or has tables this does not know.
std::vector<std::shared_ptr<const AgentConversation>> readOpenCodeSessions(const std::string &databasePath,
                                                                          OpenCodeSessions &state);

// What OpenCode's ids look like: "ses_" and letters and digits.
bool isOpenCodeSessionId(const std::string &id);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_AGENT_OPENCODE_H_

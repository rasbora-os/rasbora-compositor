// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/settings_pages.h"

#include <algorithm>

#include "base/logging.h"
#include "base/process.h"
#include "core/main_loop.h"

namespace cutefish::shell {

static const base::LogCategory cfQuickSearch("cutefish.shell.quicksearch");

std::vector<SettingsPage> parseSettingsPages(std::string_view listing)
{
    std::vector<SettingsPage> pages;
    while (!listing.empty()) {
        const size_t end = std::min(listing.find('\n'), listing.size());
        std::string_view line = listing.substr(0, end);
        listing.remove_prefix(std::min(end + 1, listing.size()));

        std::vector<std::string_view> fields;
        for (;;) {
            const size_t tab = line.find('\t');
            fields.push_back(line.substr(0, tab));
            if (tab == std::string_view::npos)
                break;
            line.remove_prefix(tab + 1);
        }
        if (fields.size() != 4 || fields[0].empty() || fields[1].empty())
            continue;
        pages.push_back({std::string(fields[0]), std::string(fields[1]), std::string(fields[2]),
                         std::string(fields[3])});
    }
    return pages;
}

SettingsPages::SettingsPages(std::vector<std::string> command)
    : m_command(std::move(command))
{
}

SettingsPages::~SettingsPages()
{
    // Killing the program reports its end, which must not reach the pages.
    if (m_process)
        m_process->onFinished = nullptr;
}

void SettingsPages::load()
{
    if (m_process && m_process->isRunning())
        return;
    reload();
}

void SettingsPages::reload()
{
    if (m_command.empty())
        return;
    if (m_process)
        m_process->onFinished = nullptr;
    m_process = std::make_unique<base::Process>(core::mainLoop());
    base::Process *process = m_process.get();
    process->onFinished = [this, process](int exitCode, bool crashed) {
        if (crashed || exitCode != 0) {
            CF_WARNING(cfQuickSearch) << "Cannot list the Settings pages:" << process->standardError();
            return;
        }
        m_pages = parseSettingsPages(process->standardOutput());
        changed();
    };
    const std::vector<std::string> arguments(m_command.begin() + 1, m_command.end());
    if (!process->start(m_command.front(), arguments))
        CF_WARNING(cfQuickSearch) << "Cannot start" << m_command.front();
}

} // namespace cutefish::shell

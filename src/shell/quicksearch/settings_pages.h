// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_SETTINGS_PAGES_H_
#define CUTEFISH_SHELL_QUICKSEARCH_SETTINGS_PAGES_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/signal.h"

namespace cutefish::base {
class Process;
}

namespace cutefish::shell {

struct SettingsPage {
    // What cutefish-settings -m takes.
    std::string name;
    std::string title;
    // Comma-separated.
    std::string terms;
    // Empty for a sidebar page.
    std::string parentTitle;
};

// The lines of cutefish-settings --list-pages; malformed lines are skipped.
std::vector<SettingsPage> parseSettingsPages(std::string_view listing);

// Asks Settings for its pages, in the background.
class SettingsPages
{
public:
    // `command` prints the listing.
    explicit SettingsPages(std::vector<std::string> command = {"cutefish-settings", "--list-pages"});
    ~SettingsPages();

    // Asks again unless an answer is coming, so a failed or outdated listing
    // does not stay; the pages known so far stay until the answer.
    void load();
    // Asks again even then, as when the language changes.
    void reload();

    // Empty until Settings answers, and when it is not installed.
    const std::vector<SettingsPage> &pages() const { return m_pages; }
    base::Signal<> changed;

private:
    std::vector<std::string> m_command;
    std::unique_ptr<base::Process> m_process;
    std::vector<SettingsPage> m_pages;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_SETTINGS_PAGES_H_

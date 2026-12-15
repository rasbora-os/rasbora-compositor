// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/quicksearch/quick_search_model.h"

#include <algorithm>
#include <optional>

#include "base/desktop_entry.h"
#include "base/i18n.h"
#include "base/strings.h"
#include "shell/common/applications.h"
#include "shell/quicksearch/calculator.h"
#include "shell/quicksearch/search_text.h"
#include "shell/quicksearch/settings_pages.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

namespace {

// A match in the title before any match in the other fields, which only count
// at the start of a word: "fi" is in every "cutefish-" id.
constexpr int kOtherFieldPenalty = 3;

struct Ranked {
    int score;
    QuickSearchResult result;
};

std::optional<int> score(const SearchQuery &query, std::string_view title,
                         const std::vector<std::string_view> &others)
{
    if (const std::optional<MatchQuality> quality = matchText(title, query))
        return int(*quality);
    std::optional<int> best;
    for (std::string_view other : others) {
        const std::optional<MatchQuality> quality = matchText(other, query);
        if (!quality || *quality == MatchQuality::Inside)
            continue;
        if (!best || int(*quality) + kOtherFieldPenalty < *best)
            best = int(*quality) + kOtherFieldPenalty;
    }
    return best;
}

void appendBest(std::vector<QuickSearchResult> &results, std::vector<Ranked> ranked, size_t limit)
{
    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const Ranked &a, const Ranked &b) { return a.score < b.score; });
    for (size_t i = 0; i < ranked.size() && i < limit; ++i)
        results.push_back(std::move(ranked[i].result));
}

} // namespace

QuickSearchModel::QuickSearchModel(Applications &applications, SettingsPages &settingsPages)
    : m_applications(applications)
    , m_settingsPages(settingsPages)
{
    m_subscriptions.push_back(m_applications.changed.connect([this] { update(); }));
    m_subscriptions.push_back(m_settingsPages.changed.connect([this] { update(); }));
}

QuickSearchModel::~QuickSearchModel() = default;

void QuickSearchModel::setQuery(std::string_view query)
{
    const std::string trimmed(base::strings::trimmed(query));
    if (trimmed == m_query)
        return;
    m_query = trimmed;
    update();
}

void QuickSearchModel::update()
{
    m_results.clear();
    if (!m_query.empty()) {
        const SearchQuery query(m_query);
        addCalculation();
        addApplications(query);
        addSettingsPages(query);
    }
    changed();
}

void QuickSearchModel::addCalculation()
{
    const std::optional<double> value = calculate(m_query);
    if (!value)
        return;
    const std::string number = formatNumber(*value);
    m_results.push_back({QuickSearchResult::Kind::Calculation, m_query + " = " + number, tr("Calculator"),
                         "accessories-calculator", number});
}

void QuickSearchModel::addApplications(const SearchQuery &query)
{
    std::vector<Ranked> ranked;
    for (const DesktopEntryPtr &entry : m_applications.applications()) {
        if (entry->terminal)
            continue;
        // Of a reverse-DNS id only the last part: every one starts with "org" or "com".
        const std::string_view id = std::string_view(entry->id).substr(entry->id.rfind('.') + 1);
        std::vector<std::string_view> others = {entry->genericName, id};
        for (const std::string &keyword : entry->keywords)
            others.push_back(keyword);
        const std::optional<int> rank = score(query, entry->name, others);
        if (!rank)
            continue;
        ranked.push_back({*rank,
                          {QuickSearchResult::Kind::Application, entry->name, tr("Application"),
                           entry->icon.empty() ? "application-x-desktop" : entry->icon, entry->id}});
    }
    appendBest(m_results, std::move(ranked), kMaxApplications);
}

void QuickSearchModel::addSettingsPages(const SearchQuery &query)
{
    const std::string icon = settingsIcon();
    std::vector<Ranked> ranked;
    for (const SettingsPage &page : m_settingsPages.pages()) {
        std::vector<std::string_view> others;
        for (std::string_view term : base::strings::splitViews(page.terms, ','))
            others.push_back(base::strings::trimmed(term));
        const std::optional<int> rank = score(query, page.title, others);
        if (!rank)
            continue;
        std::string subtitle = tr("Settings");
        if (!page.parentTitle.empty())
            subtitle += " › " + page.parentTitle;
        ranked.push_back({*rank, {QuickSearchResult::Kind::SettingsPage, page.title, subtitle, icon, page.name}});
    }
    appendBest(m_results, std::move(ranked), kMaxSettingsPages);
}

std::string QuickSearchModel::settingsIcon() const
{
    const DesktopEntryPtr settings = m_applications.byId("cutefish-settings");
    return settings && !settings->icon.empty() ? settings->icon : "preferences-system";
}

bool QuickSearchModel::activate(int row)
{
    if (row < 0 || row >= count())
        return false;
    const QuickSearchResult &result = m_results[size_t(row)];
    switch (result.kind) {
    case QuickSearchResult::Kind::Calculation:
        if (actions.copyText)
            actions.copyText(result.target);
        return true;
    case QuickSearchResult::Kind::Application: {
        const DesktopEntryPtr entry = m_applications.byId(result.target);
        if (!entry)
            return false;
        if (actions.launchApplication)
            actions.launchApplication(*entry);
        return true;
    }
    case QuickSearchResult::Kind::SettingsPage:
        if (actions.openSettingsPage)
            actions.openSettingsPage(result.target);
        return true;
    }
    return false;
}

} // namespace cutefish::shell

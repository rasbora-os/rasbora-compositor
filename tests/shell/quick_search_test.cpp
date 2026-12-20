// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "base/desktop_entry.h"
#include "loop_test_util.h"
#include "shell/quicksearch/agent_resume.h"
#include "shell/quicksearch/calculator.h"
#include "shell/quicksearch/quick_search_model.h"
#include "shell/quicksearch/search_text.h"
#include "shell/quicksearch/settings_pages.h"
#include "shell_test_util.h"
#include "temporary_directory.h"

using namespace cutefish;
using shell::QuickSearchResult;

namespace {

const char kListing[] = "wlan\tWi-Fi\twireless, WLAN, network\t\n"
                        "display\tDisplay\tmonitor, screen, resolution, brightness\t\n"
                        "hotspot\tHotspot\ttethering, share internet\tNetwork\n"
                        "general\tGeneral\t\t\n";

std::vector<std::string> titles(const shell::QuickSearchModel &model)
{
    std::vector<std::string> result;
    for (const QuickSearchResult &item : model.results())
        result.push_back(item.title);
    return result;
}

class QuickSearchModelTest : public testing::Test
{
protected:
    test::FakeApplications applications;
    shell::SettingsPages pages {{"printf", "%s", kListing}};
    shell::QuickSearchModel model {applications, pages};
    std::vector<std::string> launched;
    std::vector<std::string> opened;
    std::vector<std::string> copied;

    void SetUp() override
    {
        applications.addSimple("cutefish-settings", "Settings", "preferences-system");
        applications.addSimple("cutefish-terminal", "Terminal", "utilities-terminal", "Keywords=shell;console;\n");
        applications.addSimple("firefox", "Firefox", "firefox", "GenericName=Web Browser\n");
        applications.addSimple("display-tool", "Display Tool", "display");
        applications.addSimple("htop", "htop", "htop", "Terminal=true\n");
        applications.scan();
        pages.load();
        ASSERT_TRUE(test::runUntil([this] { return !pages.pages().empty(); }));

        model.actions.launchApplication = [this](const base::DesktopEntry &entry) { launched.push_back(entry.id); };
        model.actions.openSettingsPage = [this](const std::string &page) { opened.push_back(page); };
        model.actions.copyText = [this](const std::string &text) { copied.push_back(text); };
    }
};

} // namespace

TEST(QuickSearchCalculator, EvaluatesArithmetic)
{
    EXPECT_EQ(87, shell::calculate("12*7+3"));
    EXPECT_EQ(87, shell::calculate(" 12 × 7 + 3 "));
    EXPECT_EQ(2.5, shell::calculate("10 ÷ 4"));
    EXPECT_EQ(-4, shell::calculate("-2^2"));
    EXPECT_EQ(512, shell::calculate("2^3^2"));
    EXPECT_EQ(9, shell::calculate("(1+2)*3"));
    EXPECT_EQ(0.5, shell::calculate(".25*2"));
    EXPECT_EQ(-1, shell::calculate("2-3"));
}

TEST(QuickSearchCalculator, RejectsWhatIsNotACalculation)
{
    EXPECT_FALSE(shell::calculate("42"));
    EXPECT_FALSE(shell::calculate("-42"));
    EXPECT_FALSE(shell::calculate(""));
    EXPECT_FALSE(shell::calculate("1+"));
    EXPECT_FALSE(shell::calculate("(1+2"));
    EXPECT_FALSE(shell::calculate("1/0"));
    EXPECT_FALSE(shell::calculate("firefox"));
    EXPECT_FALSE(shell::calculate("2+x"));
}

TEST(QuickSearchCalculator, RefusesDeepNestingInsteadOfRecursing)
{
    EXPECT_EQ(3, shell::calculate(std::string(40, '(') + "1+2" + std::string(40, ')')));
    EXPECT_FALSE(shell::calculate(std::string(100000, '(') + "1+2" + std::string(100000, ')')));
    EXPECT_FALSE(shell::calculate(std::string(100000, '-') + "1+2"));
    EXPECT_FALSE(shell::calculate("2" + std::string(100000, '^')));
}

TEST(QuickSearchCalculator, FormatsWithoutNoise)
{
    EXPECT_EQ("87", shell::formatNumber(87));
    EXPECT_EQ("0.3", shell::formatNumber(*shell::calculate("0.1+0.2")));
    EXPECT_EQ("0.333333333333", shell::formatNumber(1.0 / 3));
    EXPECT_EQ("-2.5", shell::formatNumber(-2.5));
    EXPECT_EQ("0", shell::formatNumber(-0.0));
    EXPECT_EQ("1524155677489", shell::formatNumber(*shell::calculate("1234567*1234567")));
    EXPECT_EQ("-999999999999999", shell::formatNumber(-999999999999999.0));
    EXPECT_EQ("1e+15", shell::formatNumber(1e15));
    EXPECT_EQ("1.5e-07", shell::formatNumber(1.5e-7));
}

TEST(QuickSearchText, FoldsCaseAndAccents)
{
    EXPECT_EQ(shell::foldForSearch("cai dat"), shell::foldForSearch("Cài Đặt"));
    EXPECT_EQ(shell::foldForSearch("hien thi"), shell::foldForSearch("Hiển thị"));
    EXPECT_EQ(U"strasse", shell::foldForSearch("STRASSE"));
    EXPECT_EQ(shell::foldForSearch("wifi"), shell::foldForSearch("Wi-Fi"));
    EXPECT_EQ(U"wi fi", shell::foldForSearch("Wi-Fi", shell::Punctuation::AsSpace));
}

TEST(QuickSearchText, RanksPrefixThenWordStartThenInside)
{
    const auto match = [](const char *text, const char *query) {
        return shell::matchFolded(shell::foldForSearch(text), shell::foldForSearch(query));
    };
    EXPECT_EQ(shell::MatchQuality::Prefix, match("Firefox", "fir"));
    EXPECT_EQ(shell::MatchQuality::WordStart, match("Web Browser", "bro"));
    EXPECT_EQ(shell::MatchQuality::Inside, match("Firefox", "efo"));
    EXPECT_EQ(shell::MatchQuality::WordStart, match("Dock & Desktop", "desk do"));
    EXPECT_FALSE(match("Dock & Desktop", "esk ock"));
    EXPECT_FALSE(match("Firefox", "chrome"));
    EXPECT_FALSE(match("Firefox", ""));
}

TEST(QuickSearchSettingsPages, ParsesTheListing)
{
    const std::vector<shell::SettingsPage> pages = shell::parseSettingsPages(
            std::string(kListing) + "broken line\n\tNo Name\t\t\n");
    ASSERT_EQ(4u, pages.size());
    EXPECT_EQ("wlan", pages[0].name);
    EXPECT_EQ("Wi-Fi", pages[0].title);
    EXPECT_EQ("wireless, WLAN, network", pages[0].terms);
    EXPECT_EQ("", pages[0].parentTitle);
    EXPECT_EQ("Network", pages[2].parentTitle);
}

TEST(QuickSearchSettingsPages, StaysEmptyWithoutSettings)
{
    shell::SettingsPages pages({"false"});
    bool changed = false;
    const base::Subscription subscription = pages.changed.connect([&changed] { changed = true; });
    pages.load();
    test::runFor(std::chrono::milliseconds(200));
    EXPECT_FALSE(changed);
    EXPECT_TRUE(pages.pages().empty());
}

TEST(QuickSearchSettingsPages, AsksAgainOnEachLoadOnceAnswered)
{
    test::TemporaryDirectory directory;
    const std::string marker = directory.filePath("asked");
    shell::SettingsPages pages({"sh", "-c", "echo >> \"$0\"; printf 'wlan\\tWi-Fi\\t\\t\\n'", marker});
    int changes = 0;
    const base::Subscription subscription = pages.changed.connect([&changes] { ++changes; });
    pages.load();
    // An answer is coming: no second program.
    pages.load();
    ASSERT_TRUE(test::runUntil([&changes] { return changes == 1; }));
    ASSERT_EQ(1u, pages.pages().size());
    pages.load();
    ASSERT_TRUE(test::runUntil([&changes] { return changes == 2; }));
    std::ifstream file(marker);
    const std::string asked((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    EXPECT_EQ("\n\n", asked);
}

TEST_F(QuickSearchModelTest, AnEmptyQueryFindsNothing)
{
    model.setQuery("   ");
    EXPECT_EQ(0, model.count());
}

TEST_F(QuickSearchModelTest, ListsApplicationsBeforeSettingsPages)
{
    model.setQuery("disp");
    ASSERT_EQ(2, model.count());
    EXPECT_EQ(QuickSearchResult::Kind::Application, model.results()[0].kind);
    EXPECT_EQ("Display Tool", model.results()[0].title);
    EXPECT_EQ(QuickSearchResult::Kind::SettingsPage, model.results()[1].kind);
    EXPECT_EQ("Display", model.results()[1].title);
    EXPECT_EQ("preferences-system", model.results()[1].iconName);
}

TEST_F(QuickSearchModelTest, TitlesRankAboveOtherFields)
{
    applications.addSimple("helper", "Helper", "", "Keywords=browser;\n");
    applications.addSimple("brogue", "Brogue", "brogue");
    applications.scan();
    model.setQuery("bro");
    // The keyword starts with the query; Web Browser only has a word that does.
    EXPECT_EQ((std::vector<std::string> {"Brogue", "Helper", "Firefox"}), titles(model));
}

TEST_F(QuickSearchModelTest, OtherFieldsMatchOnlyAtWordStarts)
{
    // In "cutefish-settings" and "cutefish-terminal", but not at a word start.
    model.setQuery("fi");
    EXPECT_EQ((std::vector<std::string> {"Firefox", "Wi-Fi"}), titles(model));
    model.setQuery("term");
    EXPECT_EQ(std::vector<std::string> {"Terminal"}, titles(model));
    model.setQuery("cons");
    EXPECT_EQ(std::vector<std::string> {"Terminal"}, titles(model));
    model.setQuery("onsole");
    EXPECT_TRUE(titles(model).empty());
}

TEST_F(QuickSearchModelTest, IgnoresPunctuationAndStillSeesWordsAcrossIt)
{
    model.setQuery("wifi");
    EXPECT_EQ(std::vector<std::string> {"Wi-Fi"}, titles(model));
    model.setQuery("wi-fi");
    EXPECT_EQ(std::vector<std::string> {"Wi-Fi"}, titles(model));

    applications.addSimple("org.gnome.Nautilus", "Files", "system-file-manager");
    applications.addSimple("org.gnome.TextEditor", "Text Editor", "text-editor");
    applications.scan();
    model.setQuery("nautilus");
    EXPECT_EQ(std::vector<std::string> {"Files"}, titles(model));
    // Not every reverse-DNS id.
    model.setQuery("org");
    EXPECT_TRUE(titles(model).empty());
}

TEST_F(QuickSearchModelTest, FindsSettingsPagesByTheirTerms)
{
    model.setQuery("tethering");
    ASSERT_EQ(1, model.count());
    EXPECT_EQ("Hotspot", model.results()[0].title);
    EXPECT_NE(std::string::npos, model.results()[0].subtitle.find("Network"));
}

TEST_F(QuickSearchModelTest, LeavesTerminalApplicationsOut)
{
    model.setQuery("htop");
    EXPECT_EQ(0, model.count());
}

TEST_F(QuickSearchModelTest, PutsTheCalculationFirst)
{
    model.setQuery("12*7+3");
    ASSERT_EQ(1, model.count());
    EXPECT_EQ(QuickSearchResult::Kind::Calculation, model.results()[0].kind);
    EXPECT_EQ("12*7+3 = 87", model.results()[0].title);
    EXPECT_TRUE(model.activate(0));
    EXPECT_EQ(std::vector<std::string> {"87"}, copied);
}

TEST_F(QuickSearchModelTest, ActivatesApplicationsAndPages)
{
    model.setQuery("fire");
    EXPECT_TRUE(model.activate(0));
    EXPECT_EQ(std::vector<std::string> {"firefox"}, launched);

    model.setQuery("wi-fi");
    EXPECT_TRUE(model.activate(0));
    EXPECT_EQ(std::vector<std::string> {"wlan"}, opened);
    EXPECT_FALSE(model.activate(1));
}

TEST_F(QuickSearchModelTest, AnApplicationGoneSinceTheSearchIsNotLaunched)
{
    model.setQuery("fire");
    ASSERT_EQ(1, model.count());
    applications.remove("firefox");
    EXPECT_FALSE(model.activate(0));
    EXPECT_TRUE(launched.empty());
}

TEST_F(QuickSearchModelTest, FollowsSettingsReloads)
{
    int changes = 0;
    const base::Subscription subscription = model.changed.connect([&changes] { ++changes; });
    model.setQuery("wi-fi");
    ASSERT_EQ(1, changes);
    pages.reload();
    ASSERT_TRUE(test::runUntil([&changes] { return changes == 2; }));
    EXPECT_EQ(1, model.count());
}

TEST(AgentResumeTest, LinksEachAppToTheConversation)
{
    EXPECT_EQ("claude://resume?session=5f0c9d1e-0000-4000-8000-000000000003",
              shell::agentAppLink(shell::Agent::ClaudeCode, "5f0c9d1e-0000-4000-8000-000000000003"));
    EXPECT_EQ("codex://threads/5f0c9d1e-0000-4000-8000-000000000004",
              shell::agentAppLink(shell::Agent::Codex, "5f0c9d1e-0000-4000-8000-000000000004"));
    EXPECT_EQ("opencode://session/ses_0000demo", shell::agentAppLink(shell::Agent::OpenCode, "ses_0000demo"));
}

TEST(AgentResumeTest, FindsCommandsInstalledInTheHomeFolder)
{
    const test::TemporaryDirectory home;
    EXPECT_EQ(home.filePath(".local/bin/claude"), shell::agentCommandPaths(shell::Agent::ClaudeCode, home.path()).front());
    EXPECT_FALSE(shell::hasAgentCommand(shell::Agent::OpenCode, home.path()));

    ASSERT_TRUE(home.write(".opencode/bin/opencode", "#!/bin/sh\n"));
    std::filesystem::permissions(home.filePath(".opencode/bin/opencode"), std::filesystem::perms::owner_all);
    EXPECT_TRUE(shell::hasAgentCommand(shell::Agent::OpenCode, home.path()));
}

TEST(AgentResumeTest, PrefersTheAppUnlessTheSettingsSayOtherwise)
{
    using shell::ResumeTarget;
    EXPECT_EQ(ResumeTarget::Terminal, shell::resumeTarget(false, true, "app"));
    EXPECT_EQ(ResumeTarget::Terminal, shell::resumeTarget(false, false, {}));
    EXPECT_EQ(ResumeTarget::App, shell::resumeTarget(true, false, "terminal"));
    EXPECT_EQ(ResumeTarget::App, shell::resumeTarget(true, false, "ask"));
    EXPECT_EQ(ResumeTarget::App, shell::resumeTarget(true, true, {}));
    EXPECT_EQ(ResumeTarget::App, shell::resumeTarget(true, true, "window"));
    EXPECT_EQ(ResumeTarget::Ask, shell::resumeTarget(true, true, "ask"));
    EXPECT_EQ(ResumeTarget::App, shell::resumeTarget(true, true, "app"));
    EXPECT_EQ(ResumeTarget::Terminal, shell::resumeTarget(true, true, "terminal"));
}

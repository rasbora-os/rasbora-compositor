// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <algorithm>
#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

#include "base/dbus_types.h"
#include "shell/widgets/system_stats.h"
#include "shell/widgets/widget_batteries.h"
#include "shell/widgets/widget_dates.h"
#include "shell/widgets/widget_layout.h"
#include "temporary_directory.h"

using namespace cutefish;
using shell::BatteryReading;
using shell::PlacedWidget;
using shell::SystemStats;
using shell::UPowerBatteries;
using shell::WidgetCell;
using shell::WidgetKind;
using shell::WidgetLayout;
using shell::WidgetSize;

namespace {

// Room for five columns and four rows.
const base::Rect kArea(0, 32, 24 + 5 * 180, 24 + 4 * 180);

void write(const std::filesystem::path &path, const std::string &text)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << text;
}

std::string cpuLine(uint64_t user, uint64_t idle)
{
    return "cpu  " + std::to_string(user) + " 0 0 " + std::to_string(idle) + " 0 0 0 0 0 0\ncpu0 1 2 3 4\n";
}

std::string netDev(uint64_t received, uint64_t sent)
{
    return "Inter-|   Receive                                                |  Transmit\n"
           " face |bytes    packets errs drop fifo frame compressed multicast|bytes    packets errs drop fifo colls carrier compressed\n"
           "    lo: 9999 1 0 0 0 0 0 0 9999 1 0 0 0 0 0 0\n"
           "  eth0: "
            + std::to_string(received) + " 1 0 0 0 0 0 0 " + std::to_string(sent) + " 1 0 0 0 0 0 0\n";
}

} // namespace

TEST(WidgetLayoutTest, AFreshLayoutHoldsAClockAndACalendar)
{
    test::TemporaryDirectory directory;
    WidgetLayout layout(directory.path() + "/widgets.conf");

    ASSERT_EQ(layout.widgets().size(), 2u);
    EXPECT_EQ(layout.widgets()[0].kind, WidgetKind::Clock);
    EXPECT_EQ(layout.widgets()[0].cell, (WidgetCell {0, 0}));
    EXPECT_EQ(layout.widgets()[1].kind, WidgetKind::Calendar);
    EXPECT_EQ(layout.widgets()[1].cell, (WidgetCell {1, 0}));
}

TEST(WidgetLayoutTest, CellsStepByTheWidgetAndTheGap)
{
    EXPECT_EQ(WidgetLayout::grid(kArea).columns, 5);
    EXPECT_EQ(WidgetLayout::grid(kArea).rows, 4);
    EXPECT_EQ(WidgetLayout::rect(kArea, {1, 2}, WidgetSize::Medium), base::Rect(24 + 180, 32 + 24 + 360, 344, 164));
    EXPECT_EQ(WidgetLayout::nearestCell(kArea, {24 + 190, 32 + 24 + 170}, WidgetSize::Small), (WidgetCell {1, 1}));
}

TEST(WidgetLayoutTest, AddedWidgetsTakeTheFirstFreeCellsDownEachColumnAndAreKept)
{
    test::TemporaryDirectory directory;
    const std::string path = directory.path() + "/widgets.conf";
    {
        WidgetLayout layout(path);
        layout.fit({"eDP-1"}, "eDP-1", [](const std::string &) { return kArea; });
        int changes = 0;
        auto subscription = layout.changed.connect([&] { ++changes; });
        const std::optional<int> monitor = layout.add(WidgetKind::SystemMonitor, WidgetSize::Medium, "eDP-1", kArea);
        ASSERT_TRUE(monitor);
        EXPECT_EQ(layout.widget(*monitor)->cell, (WidgetCell {0, 1}));
        EXPECT_EQ(changes, 1);
        const std::optional<int> battery = layout.add(WidgetKind::Battery, WidgetSize::Small, "eDP-1", kArea);
        ASSERT_TRUE(battery);
        EXPECT_EQ(layout.widget(*battery)->cell, (WidgetCell {0, 2}));
    }

    WidgetLayout reloaded(path);
    ASSERT_EQ(reloaded.widgets().size(), 4u);
    const auto monitor = std::find_if(reloaded.widgets().begin(), reloaded.widgets().end(),
                                      [](const PlacedWidget &widget) { return widget.kind == WidgetKind::SystemMonitor; });
    ASSERT_NE(monitor, reloaded.widgets().end());
    EXPECT_EQ(monitor->size, WidgetSize::Medium);
    EXPECT_EQ(monitor->output, "eDP-1");
    EXPECT_EQ(monitor->cell, (WidgetCell {0, 1}));
}

TEST(WidgetLayoutTest, AFullDesktopRefusesAnotherWidget)
{
    test::TemporaryDirectory directory;
    WidgetLayout layout(directory.path() + "/widgets.conf");
    const base::Rect oneCell(0, 0, 24 + 180, 24 + 180);
    for (const PlacedWidget &widget : std::vector<PlacedWidget>(layout.widgets()))
        layout.remove(widget.id);

    EXPECT_TRUE(layout.add(WidgetKind::Clock, WidgetSize::Small, "eDP-1", oneCell));
    EXPECT_FALSE(layout.add(WidgetKind::Clock, WidgetSize::Small, "eDP-1", oneCell));
    EXPECT_FALSE(layout.add(WidgetKind::Calendar, WidgetSize::Medium, "eDP-1", kArea.adjusted(0, 0, -720, 0)));
}

TEST(WidgetLayoutTest, AWidgetMovedOntoAnotherTakesTheNearestFreeCell)
{
    test::TemporaryDirectory directory;
    WidgetLayout layout(directory.path() + "/widgets.conf");
    const int clock = layout.widgets()[0].id;

    EXPECT_TRUE(layout.move(clock, "eDP-1", {3, 2}, kArea));
    EXPECT_EQ(layout.widget(clock)->cell, (WidgetCell {3, 2}));

    const int calendar = layout.widgets()[1].id;
    EXPECT_TRUE(layout.move(calendar, "eDP-1", {3, 2}, kArea));
    const WidgetCell landed = layout.widget(calendar)->cell;
    EXPECT_NE(landed, (WidgetCell {3, 2}));
    EXPECT_LE(std::abs(landed.column - 3) + std::abs(landed.row - 2), 1);
}

TEST(WidgetLayoutTest, WidgetsOfAMissingOutputMoveToThePrimaryOneWithoutOverlapping)
{
    test::TemporaryDirectory directory;
    WidgetLayout layout(directory.path() + "/widgets.conf");
    layout.fit({"eDP-1"}, "eDP-1", [](const std::string &) { return kArea; });
    const std::optional<int> monitor = layout.add(WidgetKind::SystemMonitor, WidgetSize::Small, "HDMI-1", kArea);
    ASSERT_TRUE(monitor);
    EXPECT_EQ(layout.widget(*monitor)->cell, (WidgetCell {0, 0}));

    layout.fit({"eDP-1"}, "eDP-1", [](const std::string &) { return kArea; });

    EXPECT_EQ(layout.widget(*monitor)->output, "eDP-1");
    for (const PlacedWidget &widget : layout.widgets()) {
        if (widget.id != *monitor)
            EXPECT_NE(widget.cell, layout.widget(*monitor)->cell);
    }
}

TEST(SystemStatsTest, ReadsLoadMemoryNetworkAndUptimeFromProc)
{
    test::TemporaryDirectory directory;
    const std::filesystem::path proc = directory.path();
    write(proc / "stat", cpuLine(100, 900));
    write(proc / "net/dev", netDev(1000, 500));
    write(proc / "meminfo",
          "MemTotal:        8000000 kB\nMemFree:         1000000 kB\nMemAvailable:    2000000 kB\n"
          "HugePages_Total:       0\n");
    write(proc / "uptime", "93784.50 12345.00\n");

    SystemStats stats(proc.string(), proc.string());
    const auto start = std::chrono::steady_clock::now();
    stats.update(start);
    EXPECT_TRUE(stats.cpuHistory().empty());

    write(proc / "stat", cpuLine(400, 1600));
    write(proc / "net/dev", netDev(5000, 2500));
    stats.update(start + std::chrono::seconds(2));

    const shell::SystemSample &sample = stats.sample();
    EXPECT_DOUBLE_EQ(sample.cpu, 0.3);
    ASSERT_EQ(stats.cpuHistory().size(), 1u);
    EXPECT_EQ(sample.memoryTotal, uint64_t(8000000) * 1024);
    EXPECT_EQ(sample.memoryUsed, uint64_t(6000000) * 1024);
    EXPECT_DOUBLE_EQ(sample.received, 2000);
    EXPECT_DOUBLE_EQ(sample.sent, 1000);
    EXPECT_DOUBLE_EQ(sample.uptimeSeconds, 93784.5);
    EXPECT_GT(sample.diskTotal, 0u);
}

TEST(SystemStatsTest, KeepsTheLastTwentyFourLoads)
{
    test::TemporaryDirectory directory;
    const std::filesystem::path proc = directory.path();
    SystemStats stats(proc.string(), proc.string());
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i <= 30; ++i) {
        write(proc / "stat", cpuLine(uint64_t(i) * 10, uint64_t(i) * 90));
        stats.update(start + std::chrono::seconds(i));
    }
    EXPECT_EQ(stats.cpuHistory().size(), SystemStats::kHistory);
}

TEST(SystemStatsTest, FormatsSizesRatesAndUptime)
{
    EXPECT_EQ(SystemStats::formatBytes(512), "512 B");
    EXPECT_EQ(SystemStats::formatBytes(1.5e9), "1.5 GB");
    EXPECT_EQ(SystemStats::formatBytes(256e9), "256 GB");
    EXPECT_EQ(SystemStats::formatRate(2.4e6), "2.4 MB/s");
    EXPECT_EQ(SystemStats::formatUptime(93784), "1 day, 2 hours");
    EXPECT_EQ(SystemStats::formatUptime(3720), "1 hour, 2 minutes");
    EXPECT_EQ(SystemStats::formatUptime(59), "0 minutes");
}

TEST(WidgetBatteriesTest, ReadsTheComputersAndAMousesBattery)
{
    using base::dbus::Variant;
    const std::optional<BatteryReading> computer = UPowerBatteries::readingOf({
            {"IsPresent", Variant(true)},
            {"PowerSupply", Variant(true)},
            {"Type", Variant(uint32_t(2))},
            {"Percentage", Variant(76.6)},
            {"State", Variant(uint32_t(1))},
            {"Model", Variant(std::string("DYNB1"))},
    });
    ASSERT_TRUE(computer);
    EXPECT_EQ(computer->kind, BatteryReading::Kind::Computer);
    EXPECT_EQ(computer->name, "This Computer");
    EXPECT_EQ(computer->percent, 77);
    EXPECT_TRUE(computer->charging);

    const std::optional<BatteryReading> mouse = UPowerBatteries::readingOf({
            {"IsPresent", Variant(true)},
            {"Type", Variant(uint32_t(5))},
            {"Percentage", Variant(12.0)},
            {"State", Variant(uint32_t(2))},
            {"Model", Variant(std::string("Wireless Mouse"))},
    });
    ASSERT_TRUE(mouse);
    EXPECT_EQ(mouse->kind, BatteryReading::Kind::Mouse);
    EXPECT_EQ(mouse->name, "Wireless Mouse");
    EXPECT_FALSE(mouse->charging);

    EXPECT_FALSE(UPowerBatteries::readingOf({{"IsPresent", Variant(false)}, {"Percentage", Variant(50.0)}}));
}

TEST(WidgetDatesTest, CountsTheMonthAndNamesItsDays)
{
    EXPECT_EQ(shell::daysInMonth(2028, 2), 29);
    EXPECT_EQ(shell::daysInMonth(2026, 2), 28);
    EXPECT_EQ(shell::daysInMonth(2026, 12), 31);
    // 1 December 2026 is a Tuesday.
    EXPECT_EQ(shell::weekdayOf(2026, 12, 1), 2);
    EXPECT_EQ(shell::cityOfZone("America/New_York"), "New York");
    EXPECT_EQ(shell::cityOfZone("America/Argentina/Buenos_Aires"), "Buenos Aires");
}

TEST(WidgetDatesTest, WritesTheTimeInEitherFormat)
{
    shell::WallTime time;
    time.hour = 21;
    time.minute = 5;
    EXPECT_EQ(shell::formatClockTime(time, true), "21:05");
    EXPECT_EQ(shell::formatClockTime(time, false), "9:05 PM");
    time.hour = 0;
    EXPECT_EQ(shell::formatClockTime(time, false), "12:05 AM");
}

// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/widget_dates.h"

#include <cstdio>
#include <ctime>
#include <stdexcept>

#include "base/i18n.h"

using cutefish::i18n::format;
using cutefish::i18n::tr;
using cutefish::i18n::trNoop;

namespace cutefish::shell {

static WallTime wallTimeOf(std::chrono::local_seconds local)
{
    const auto days = std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date(days);
    const std::chrono::hh_mm_ss<std::chrono::seconds> clock(local - days);
    WallTime time;
    time.year = int(date.year());
    time.month = int(unsigned(date.month()));
    time.day = int(unsigned(date.day()));
    time.weekday = int(std::chrono::weekday(days).c_encoding());
    time.hour = int(clock.hours().count());
    time.minute = int(clock.minutes().count());
    time.second = int(clock.seconds().count());
    return time;
}

WallTime localWallTime(std::chrono::system_clock::time_point time)
{
    const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
    std::tm local {};
    localtime_r(&seconds, &local);
    WallTime wall;
    wall.year = local.tm_year + 1900;
    wall.month = local.tm_mon + 1;
    wall.day = local.tm_mday;
    wall.weekday = local.tm_wday;
    wall.hour = local.tm_hour;
    wall.minute = local.tm_min;
    wall.second = local.tm_sec;
    return wall;
}

std::optional<WallTime> zonedWallTime(std::chrono::system_clock::time_point time, const std::string &zone)
{
    try {
        const std::chrono::time_zone *timeZone = std::chrono::locate_zone(zone);
        return wallTimeOf(std::chrono::floor<std::chrono::seconds>(timeZone->to_local(time)));
    } catch (const std::runtime_error &) {
        return std::nullopt;
    }
}

std::string localZoneName()
{
    try {
        return std::string(std::chrono::current_zone()->name());
    } catch (const std::runtime_error &) {
        return {};
    }
}

std::string cityOfZone(const std::string &zone)
{
    std::string city = zone.substr(zone.rfind('/') + 1);
    for (char &c : city) {
        if (c == '_')
            c = ' ';
    }
    return city;
}

std::string weekdayName(int weekday)
{
    static const char *const kNames[] = {trNoop("Sunday"),   trNoop("Monday"), trNoop("Tuesday"), trNoop("Wednesday"),
                                         trNoop("Thursday"), trNoop("Friday"), trNoop("Saturday")};
    return tr(kNames[((weekday % 7) + 7) % 7]);
}

std::string weekdayInitial(int weekday)
{
    // Each needs its own context: Tuesday and Thursday share an initial in English.
    static const char *const kInitials[] = {trNoop("S"), trNoop("M"), trNoop("T"), trNoop("W"),
                                            trNoop("T"), trNoop("F"), trNoop("S")};
    static const char *const kContexts[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                            "Thursday", "Friday", "Saturday"};
    const int index = ((weekday % 7) + 7) % 7;
    return i18n::trc(kContexts[index], kInitials[index]);
}

std::string monthName(int month)
{
    static const char *const kNames[] = {trNoop("January"), trNoop("February"), trNoop("March"),
                                         trNoop("April"),   trNoop("May"),      trNoop("June"),
                                         trNoop("July"),    trNoop("August"),   trNoop("September"),
                                         trNoop("October"), trNoop("November"), trNoop("December")};
    return tr(kNames[(((month - 1) % 12) + 12) % 12]);
}

std::string formatClockTime(const WallTime &time, bool twentyFourHour)
{
    char minutes[3];
    std::snprintf(minutes, sizeof(minutes), "%02d", time.minute);
    if (twentyFourHour) {
        char hours[3];
        std::snprintf(hours, sizeof(hours), "%02d", time.hour);
        return format(tr("{hours}:{minutes}"), {{"hours", hours}, {"minutes", minutes}});
    }
    const int hour = time.hour % 12 == 0 ? 12 : time.hour % 12;
    const std::string hours = std::to_string(hour);
    return format(time.hour < 12 ? tr("{hours}:{minutes} AM") : tr("{hours}:{minutes} PM"),
                  {{"hours", hours}, {"minutes", minutes}});
}

int daysInMonth(int year, int month)
{
    const std::chrono::year_month_day_last last {std::chrono::year {year},
                                                 std::chrono::month_day_last {std::chrono::month {unsigned(month)}}};
    return int(unsigned(last.day()));
}

int weekdayOf(int year, int month, int day)
{
    const std::chrono::year_month_day date {std::chrono::year {year}, std::chrono::month {unsigned(month)},
                                            std::chrono::day {unsigned(day)}};
    return int(std::chrono::weekday(std::chrono::sys_days(date)).c_encoding());
}

} // namespace cutefish::shell

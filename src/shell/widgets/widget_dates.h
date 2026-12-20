// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_WIDGET_DATES_H_
#define CUTEFISH_SHELL_WIDGETS_WIDGET_DATES_H_

#include <chrono>
#include <optional>
#include <string>

namespace cutefish::shell {

struct WallTime {
    int year = 1970;
    // 1 to 12.
    int month = 1;
    int day = 1;
    // 0 for Sunday.
    int weekday = 4;
    int hour = 0;
    int minute = 0;
    int second = 0;
};

// In the system's time zone.
WallTime localWallTime(std::chrono::system_clock::time_point time);
// In an IANA zone; nullopt when the time zone database does not know it.
std::optional<WallTime> zonedWallTime(std::chrono::system_clock::time_point time, const std::string &zone);
// The system's zone, such as "Asia/Ho_Chi_Minh"; empty when unknown.
std::string localZoneName();
// "Ho Chi Minh" for "Asia/Ho_Chi_Minh".
std::string cityOfZone(const std::string &zone);

// Translated.
std::string weekdayName(int weekday);
// One letter, Monday first in the calendar's header.
std::string weekdayInitial(int weekday);
std::string monthName(int month);
// "14:05", or "2:05 PM".
std::string formatClockTime(const WallTime &time, bool twentyFourHour);

int daysInMonth(int year, int month);
// 0 for Sunday.
int weekdayOf(int year, int month, int day);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_WIDGET_DATES_H_

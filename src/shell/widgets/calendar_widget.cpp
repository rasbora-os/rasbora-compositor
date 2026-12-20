// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <algorithm>
#include <vector>

#include "base/i18n.h"
#include "shell/widgets/widget_dates.h"
#include "shell/widgets/widget_view.h"
#include "ui/label.h"
#include "ui/painter.h"

using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace cutefish::shell {

namespace {

using namespace widget_metrics;

constexpr int kWeeks = 6;
constexpr double kHeaderHeight = 14;
constexpr double kDayHeight = 16;
constexpr double kTodayDiameter = 16;
// The medium widget's date column.
constexpr double kDateColumn = 104;

class CalendarWidget final : public WidgetView
{
public:
    CalendarWidget(WidgetSize size, const WidgetData &data)
        : WidgetView(WidgetKind::Calendar, size, data)
        , m_month(addText(11, 700, ui::ColorId::Highlight))
    {
        for (int i = 0; i < 7; ++i) {
            ui::Label *initial = addText(10, 600, ui::ColorId::DisabledText);
            initial->setText(weekdayInitial((i + 1) % 7));
            initial->setTextAlignment(ui::Label::TextAlignment::Center);
            m_initials.push_back(initial);
        }
        for (int i = 0; i < kWeeks * 7; ++i) {
            ui::Label *day = addText(10, 400, ui::ColorId::Text);
            day->setTextAlignment(ui::Label::TextAlignment::Center);
            day->setVerticallyCentered(true);
            m_days.push_back(day);
        }
        if (size != WidgetSize::Small) {
            m_weekday = addText(11, 700, ui::ColorId::Highlight);
            m_date = addText(44, 600, ui::ColorId::Text);
            m_monthYear = addText(12, 400, ui::ColorId::DisabledText);
        }
        refresh();
    }

    void refresh() override
    {
        const WallTime now = localWallTime(data().now);
        m_month->setText(monthName(now.month));
        // Monday first.
        const int lead = (weekdayOf(now.year, now.month, 1) + 6) % 7;
        const int days = daysInMonth(now.year, now.month);
        m_weeks = (lead + days + 6) / 7;
        m_today = lead + now.day - 1;
        for (int i = 0; i < int(m_days.size()); ++i) {
            const int day = i - lead + 1;
            m_days[i]->setText(day >= 1 && day <= days ? std::to_string(day) : std::string());
            m_days[i]->setVisible(i < m_weeks * 7);
            m_days[i]->setWeight(i == m_today ? 700 : 400);
            m_days[i]->setColor(i == m_today ? ui::ColorId::HighlightedText : ui::ColorId::Text);
        }
        if (m_weekday) {
            m_weekday->setText(weekdayName(now.weekday));
            m_date->setText(std::to_string(now.day));
            m_monthYear->setText(
                    format(tr("{month} {year}"), {{"month", monthName(now.month)}, {"year", std::to_string(now.year)}}));
        }
        requestLayout();
        requestPaint();
    }

protected:
    void layout() override
    {
        ui::RectF grid = contentRect();
        if (m_weekday) {
            const ui::RectF content = contentRect();
            m_weekday->setGeometry({content.x, content.y, kDateColumn, 16});
            m_date->setGeometry({content.x, content.y + 16, kDateColumn, 56});
            m_monthYear->setGeometry({content.x, content.bottom() - 16, kDateColumn, 16});
            grid.x += kDateColumn + 20;
            grid.width -= kDateColumn + 20;
        }
        m_month->setGeometry({grid.x, grid.y, grid.width, kHeaderHeight});
        const double column = grid.width / 7;
        const double headerTop = grid.y + kHeaderHeight + 4;
        for (int i = 0; i < 7; ++i)
            m_initials[i]->setGeometry({grid.x + column * i, headerTop, column, kHeaderHeight});
        const double daysTop = headerTop + kHeaderHeight;
        for (int i = 0; i < int(m_days.size()); ++i) {
            m_days[i]->setGeometry(
                    {grid.x + column * (i % 7), daysTop + kDayHeight * (i / 7), column, kDayHeight});
        }
    }

    void paint(ui::Painter &painter) override
    {
        if (m_today < 0 || m_today >= int(m_days.size()))
            return;
        const ui::RectF cell = m_days[m_today]->geometry();
        painter.fillEllipse({cell.x + (cell.width - kTodayDiameter) / 2, cell.y + (cell.height - kTodayDiameter) / 2,
                             kTodayDiameter, kTodayDiameter},
                            accent());
    }

private:
    ui::Label *m_month;
    ui::Label *m_weekday = nullptr;
    ui::Label *m_date = nullptr;
    ui::Label *m_monthYear = nullptr;
    std::vector<ui::Label *> m_initials;
    std::vector<ui::Label *> m_days;
    int m_weeks = 5;
    int m_today = -1;
};

} // namespace

std::unique_ptr<WidgetView> createCalendarWidget(WidgetSize size, const WidgetData &data)
{
    return std::make_unique<CalendarWidget>(size, data);
}

} // namespace cutefish::shell

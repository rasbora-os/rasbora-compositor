// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <cmath>
#include <numbers>
#include <vector>

#include "base/i18n.h"
#include "shell/widgets/widget_dates.h"
#include "shell/widgets/widget_view.h"
#include "ui/color_provider.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/path.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

namespace {

using namespace widget_metrics;

// The face of a small widget; a medium one has it at its leading edge.
constexpr double kFace = kCell - 2 * kPadding;
constexpr double kNumeralRadius = kFace / 2 - 14;
constexpr int kCityRows = 3;

struct City {
    std::string zone;
    std::string name;
};

class ClockWidget final : public WidgetView
{
public:
    ClockWidget(WidgetSize size, const WidgetData &data)
        : WidgetView(WidgetKind::Clock, size, data)
    {
        for (int hour = 1; hour <= 12; ++hour) {
            ui::Label *numeral = addText(13, 600, ui::ColorId::Text);
            numeral->setText(std::to_string(hour));
            numeral->setTextAlignment(ui::Label::TextAlignment::Center);
            numeral->setVerticallyCentered(true);
            m_numerals.push_back(numeral);
        }
        if (size != WidgetSize::Small) {
            const std::string local = localZoneName();
            m_cities.push_back({local, local.empty() ? tr("Here") : cityOfZone(local)});
            for (const auto &[zone, name] :
                 {std::pair<const char *, std::string> {"Europe/London", tr("London")},
                  std::pair<const char *, std::string> {"America/New_York", tr("New York")}}) {
                if (zone != local)
                    m_cities.push_back({zone, name});
            }
            m_cities.resize(std::min<size_t>(m_cities.size(), kCityRows));
            for (size_t i = 0; i < m_cities.size(); ++i) {
                Row row;
                row.name = addText(13, 600, ui::ColorId::Text);
                row.name->setText(m_cities[i].name);
                row.day = addText(11, 400, ui::ColorId::DisabledText);
                row.time = addText(20, 500, ui::ColorId::Text);
                row.time->setTextAlignment(ui::Label::TextAlignment::Right);
                row.time->setVerticallyCentered(true);
                m_rows.push_back(row);
            }
        }
        refresh();
    }

    void refresh() override
    {
        m_time = localWallTime(data().now);
        for (size_t i = 0; i < m_rows.size(); ++i) {
            const std::optional<WallTime> time =
                    m_cities[i].zone.empty() ? std::optional<WallTime>(m_time)
                                             : zonedWallTime(data().now, m_cities[i].zone);
            m_rows[i].day->setText(time ? weekdayName(time->weekday) : std::string());
            m_rows[i].time->setText(time ? formatClockTime(*time, data().twentyFourHour) : std::string());
        }
        requestPaint();
    }

protected:
    void layout() override
    {
        const ui::RectF content = contentRect();
        const ui::PointF center = faceCenter();
        for (size_t i = 0; i < m_numerals.size(); ++i) {
            const double angle = double(i + 1) / 12 * 2 * std::numbers::pi;
            const ui::PointF at {center.x + std::sin(angle) * kNumeralRadius,
                                 center.y - std::cos(angle) * kNumeralRadius};
            m_numerals[i]->setGeometry({at.x - 12, at.y - 9, 24, 18});
        }
        if (m_rows.empty())
            return;
        const double left = content.x + kFace + 20;
        const double width = content.right() - left;
        const double rowHeight = content.height / kCityRows;
        for (size_t i = 0; i < m_rows.size(); ++i) {
            const double top = content.y + rowHeight * double(i);
            const double timeWidth = std::min(m_rows[i].time->sizeHint().width, width / 2);
            const double textWidth = width - timeWidth - 8;
            m_rows[i].name->setGeometry({left, top + rowHeight / 2 - 17, textWidth, 18});
            m_rows[i].day->setGeometry({left, top + rowHeight / 2 + 1, textWidth, 16});
            m_rows[i].time->setGeometry({content.right() - timeWidth, top, timeWidth, rowHeight});
        }
    }

    void paint(ui::Painter &painter) override
    {
        const ui::PointF center = faceCenter();
        painter.fillEllipse({center.x - kFace / 2, center.y - kFace / 2, kFace, kFace},
                            ui::color(ui::ColorId::Background));

        const ui::Color hands = ui::color(ui::ColorId::Text);
        const double minutes = m_time.minute + m_time.second / 60.0;
        const double hours = (m_time.hour % 12) + minutes / 60;
        drawHand(painter, center, hours / 12, 0, kFace * 0.25, 5, hands);
        drawHand(painter, center, minutes / 60, 0, kFace * 0.38, 3.5, hands);
        drawHand(painter, center, m_time.second / 60.0, -10, kFace * 0.42, 1.5, accent());
        painter.fillEllipse({center.x - 3.5, center.y - 3.5, 7, 7}, accent());

        if (m_rows.size() < 2)
            return;
        const ui::RectF content = contentRect();
        const double left = content.x + kFace + 20;
        const double rowHeight = content.height / kCityRows;
        for (size_t i = 1; i < m_rows.size(); ++i) {
            painter.drawHorizontalLine(left, content.y + rowHeight * double(i), content.right() - left,
                                       ui::color(ui::ColorId::Separator));
        }
    }

private:
    struct Row {
        ui::Label *name = nullptr;
        ui::Label *day = nullptr;
        ui::Label *time = nullptr;
    };

    ui::PointF faceCenter() const
    {
        const ui::RectF content = contentRect();
        return {content.x + kFace / 2, content.y + content.height / 2};
    }

    // `turn` of a full circle from twelve o'clock, from `back` behind the
    // centre to `length` in front of it.
    static void drawHand(ui::Painter &painter, ui::PointF center, double turn, double back, double length,
                         double width, ui::Color color)
    {
        const double angle = turn * 2 * std::numbers::pi;
        const double dx = std::sin(angle);
        const double dy = -std::cos(angle);
        ui::Path hand;
        hand.moveTo(center.x + dx * back, center.y + dy * back);
        hand.lineTo(center.x + dx * length, center.y + dy * length);
        painter.strokePath(hand, color, width);
    }

    std::vector<ui::Label *> m_numerals;
    std::vector<City> m_cities;
    std::vector<Row> m_rows;
    WallTime m_time;
};

} // namespace

std::unique_ptr<WidgetView> createClockWidget(WidgetSize size, const WidgetData &data)
{
    return std::make_unique<ClockWidget>(size, data);
}

} // namespace cutefish::shell

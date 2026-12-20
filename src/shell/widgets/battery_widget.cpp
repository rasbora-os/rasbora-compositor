// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <algorithm>
#include <vector>

#include "base/i18n.h"
#include "shell/widgets/widget_batteries.h"
#include "shell/widgets/widget_view.h"
#include "ui/color_provider.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/theme.h"

using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace cutefish::shell {

namespace {

using namespace widget_metrics;

constexpr int kMediumRings = 4;
constexpr double kSmallRing = 72;
constexpr double kMediumRing = 64;
constexpr double kSmallStroke = 7;
constexpr double kMediumStroke = 6;
constexpr int kLowPercent = 20;

class BatteryWidget final : public WidgetView
{
public:
    BatteryWidget(WidgetSize size, const WidgetData &data)
        : WidgetView(WidgetKind::Battery, size, data)
        , m_empty(addText(13, 400, ui::ColorId::DisabledText))
    {
        m_empty->setText(tr("No Batteries"));
        m_empty->setTextAlignment(ui::Label::TextAlignment::Center);
        m_empty->setVerticallyCentered(true);
        m_empty->setWrap(true);
        const int rings = size == WidgetSize::Small ? 1 : kMediumRings;
        for (int i = 0; i < rings; ++i) {
            Slot slot;
            slot.percent = addText(size == WidgetSize::Small ? 15 : 13, 600, ui::ColorId::Text);
            slot.percent->setTextAlignment(ui::Label::TextAlignment::Center);
            slot.percent->setVerticallyCentered(true);
            slot.name = addText(size == WidgetSize::Small ? 13 : 11, size == WidgetSize::Small ? 600 : 400,
                                size == WidgetSize::Small ? ui::ColorId::Text : ui::ColorId::DisabledText);
            if (size != WidgetSize::Small)
                slot.name->setTextAlignment(ui::Label::TextAlignment::Center);
            m_slots.push_back(slot);
        }
        if (size == WidgetSize::Small)
            m_status = addText(12, 400, ui::ColorId::DisabledText);
        refresh();
    }

    void refresh() override
    {
        m_readings = data().batteries ? data().batteries->readings() : std::vector<BatteryReading>();
        if (m_readings.size() > m_slots.size())
            m_readings.resize(m_slots.size());
        m_empty->setVisible(m_readings.empty());
        for (size_t i = 0; i < m_slots.size(); ++i) {
            const bool shown = i < m_readings.size();
            m_slots[i].percent->setVisible(shown);
            m_slots[i].name->setVisible(shown);
            if (!shown)
                continue;
            m_slots[i].percent->setText(
                    format(tr("{percent}%"), {{"percent", std::to_string(m_readings[i].percent)}}));
            m_slots[i].name->setText(m_readings[i].name);
        }
        if (m_status) {
            m_status->setVisible(!m_readings.empty());
            if (!m_readings.empty())
                m_status->setText(m_readings.front().charging ? tr("Charging") : tr("On Battery"));
        }
        requestLayout();
        requestPaint();
    }

protected:
    void layout() override
    {
        const ui::RectF content = contentRect();
        m_empty->setGeometry(content);
        if (widgetSize() == WidgetSize::Small) {
            const ui::RectF ring = ringRect(0);
            m_slots[0].percent->setGeometry(ring);
            m_slots[0].name->setGeometry({content.x, content.bottom() - 36, content.width, 18});
            m_status->setGeometry({content.x, content.bottom() - 16, content.width, 16});
            return;
        }
        for (size_t i = 0; i < m_slots.size(); ++i) {
            const ui::RectF ring = ringRect(i);
            m_slots[i].percent->setGeometry(ring);
            const double column = content.width / kMediumRings;
            m_slots[i].name->setGeometry({content.x + column * double(i), ring.bottom() + 8, column, 16});
        }
    }

    void paint(ui::Painter &painter) override
    {
        const bool small = widgetSize() == WidgetSize::Small;
        for (size_t i = 0; i < m_readings.size(); ++i) {
            const ui::RectF ring = ringRect(i);
            const double stroke = small ? kSmallStroke : kMediumStroke;
            const ui::Color color = m_readings[i].percent <= kLowPercent && !m_readings[i].charging
                                            ? ui::color(ui::ColorId::DestructiveAction)
                                            : ui::accent::green;
            drawRing(painter, {ring.x + ring.width / 2, ring.y + ring.height / 2}, ring.width / 2 - stroke / 2,
                     stroke, m_readings[i].percent / 100.0, color);
        }
    }

private:
    struct Slot {
        ui::Label *percent = nullptr;
        ui::Label *name = nullptr;
    };

    ui::RectF ringRect(size_t index) const
    {
        const ui::RectF content = contentRect();
        if (widgetSize() == WidgetSize::Small)
            return {content.x, content.y, kSmallRing, kSmallRing};
        const double column = content.width / kMediumRings;
        // The ring and its name, 8 apart, centred down the widget.
        const double top = content.y + (content.height - kMediumRing - 8 - 16) / 2;
        return {content.x + column * double(index) + (column - kMediumRing) / 2, top, kMediumRing, kMediumRing};
    }

    ui::Label *m_empty;
    ui::Label *m_status = nullptr;
    std::vector<Slot> m_slots;
    std::vector<BatteryReading> m_readings;
};

} // namespace

std::unique_ptr<WidgetView> createBatteryWidget(WidgetSize size, const WidgetData &data)
{
    return std::make_unique<BatteryWidget>(size, data);
}

} // namespace cutefish::shell

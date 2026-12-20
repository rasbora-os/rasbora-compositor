// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <algorithm>
#include <cmath>
#include <vector>

#include "base/i18n.h"
#include "shell/widgets/system_stats.h"
#include "shell/widgets/widget_view.h"
#include "ui/label.h"
#include "ui/painter.h"

using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace cutefish::shell {

namespace {

using namespace widget_metrics;

constexpr double kMeterHeight = 6;
constexpr double kBarGap = 2;
// The medium widget's meters column.
constexpr double kMetersColumn = 140;
constexpr double kHeaderHeight = 18;
constexpr double kRowGap = 12;

std::string percentText(double fraction)
{
    return format(tr("{percent}%"), {{"percent", std::to_string(int(std::lround(fraction * 100)))}});
}

double fractionOf(uint64_t used, uint64_t total)
{
    return total > 0 ? double(used) / double(total) : 0;
}

class SystemMonitorWidget final : public WidgetView
{
public:
    SystemMonitorWidget(WidgetSize size, const WidgetData &data)
        : WidgetView(WidgetKind::SystemMonitor, size, data)
        , m_cpuLabel(addText(12, 600, ui::ColorId::DisabledText))
        , m_cpuValue(addText(22, 600, ui::ColorId::Text))
    {
        m_cpuLabel->setText(tr("CPU"));
        m_cpuValue->setTextAlignment(ui::Label::TextAlignment::Right);
        if (size == WidgetSize::Large) {
            m_title = addText(15, 600, ui::ColorId::Text);
            m_title->setText(tr("System"));
            m_uptime = addText(12, 400, ui::ColorId::DisabledText);
            m_uptime->setTextAlignment(ui::Label::TextAlignment::Right);
        }
        const bool large = size == WidgetSize::Large;
        const int meters = size == WidgetSize::Small ? 1 : 2;
        for (int i = 0; i < meters; ++i) {
            Meter meter;
            meter.name = addText(large ? 13 : 12, 600, large ? ui::ColorId::Text : ui::ColorId::DisabledText);
            meter.name->setText(i == 0 ? tr("Memory") : tr("Disk"));
            meter.value = addText(large ? 13 : 12, 400, large ? ui::ColorId::DisabledText : ui::ColorId::Text);
            meter.value->setTextAlignment(ui::Label::TextAlignment::Right);
            m_meters.push_back(meter);
        }
        if (large) {
            m_networkName = addText(13, 600, ui::ColorId::Text);
            m_networkName->setText(tr("Network"));
            m_networkValue = addText(13, 400, ui::ColorId::DisabledText);
            m_networkValue->setTextAlignment(ui::Label::TextAlignment::Right);
        }
        refresh();
    }

    void refresh() override
    {
        SystemSample sample;
        if (data().stats) {
            sample = data().stats->sample();
            m_history.assign(data().stats->cpuHistory().begin(), data().stats->cpuHistory().end());
        }
        m_cpuValue->setText(percentText(sample.cpu));
        const bool large = widgetSize() == WidgetSize::Large;
        const auto usage = [&](uint64_t used, uint64_t total) {
            if (!large)
                return percentText(fractionOf(used, total));
            return format(tr("{used} of {total}"), {{"used", SystemStats::formatBytes(double(used))},
                                                    {"total", SystemStats::formatBytes(double(total))}});
        };
        m_fractions.clear();
        m_meters[0].value->setText(usage(sample.memoryUsed, sample.memoryTotal));
        m_fractions.push_back(fractionOf(sample.memoryUsed, sample.memoryTotal));
        if (m_meters.size() > 1) {
            m_meters[1].value->setText(usage(sample.diskUsed, sample.diskTotal));
            m_fractions.push_back(fractionOf(sample.diskUsed, sample.diskTotal));
        }
        if (m_uptime) {
            m_uptime->setText(format(tr("Up {time}"), {{"time", SystemStats::formatUptime(sample.uptimeSeconds)}}));
            m_networkValue->setText(format(tr("↓ {received}   ↑ {sent}"),
                                           {{"received", SystemStats::formatRate(sample.received)},
                                            {"sent", SystemStats::formatRate(sample.sent)}}));
        }
        requestLayout();
        requestPaint();
    }

protected:
    void layout() override
    {
        const ui::RectF content = contentRect();
        switch (widgetSize()) {
        case WidgetSize::Small: {
            m_bars = {content.x, content.y + 34, content.width, content.height - 34 - 28};
            layoutCpuHeader({content.x, content.y, content.width});
            m_meters[0].name->setGeometry({content.x, content.bottom() - 16, content.width / 2, 16});
            m_meters[0].value->setGeometry({content.x + content.width / 2, content.bottom() - 16, content.width / 2, 16});
            m_meterRects.clear();
            break;
        }
        case WidgetSize::Medium: {
            const double cpuWidth = content.width - kMetersColumn - 20;
            layoutCpuHeader({content.x, content.y, cpuWidth});
            m_bars = {content.x, content.y + 34, cpuWidth, content.height - 34};
            const double left = content.right() - kMetersColumn;
            m_meterRects.clear();
            for (size_t i = 0; i < m_meters.size(); ++i) {
                // Top and bottom of the column.
                const double top = i == 0 ? content.y : content.bottom() - 16 - 6 - kMeterHeight;
                m_meters[i].name->setGeometry({left, top, kMetersColumn / 2, 16});
                m_meters[i].value->setGeometry({left + kMetersColumn / 2, top, kMetersColumn / 2, 16});
                m_meterRects.push_back({left, top + 16 + 6, kMetersColumn, kMeterHeight});
            }
            break;
        }
        case WidgetSize::Large: {
            m_title->setGeometry({content.x, content.y, content.width / 2, kHeaderHeight});
            m_uptime->setGeometry({content.x + content.width / 2, content.y, content.width / 2, kHeaderHeight});
            // From the bottom up: the network, then the meters.
            double bottom = content.bottom();
            m_networkName->setGeometry({content.x, bottom - 18, content.width / 2, 18});
            m_networkValue->setGeometry({content.x + content.width / 3, bottom - 18, content.width * 2 / 3, 18});
            bottom -= 18 + kRowGap;
            m_meterRects.assign(m_meters.size(), {});
            for (size_t i = m_meters.size(); i-- > 0;) {
                const double top = bottom - 18 - 6 - kMeterHeight;
                m_meters[i].name->setGeometry({content.x, top, content.width / 2, 18});
                m_meters[i].value->setGeometry({content.x + content.width / 3, top, content.width * 2 / 3, 18});
                m_meterRects[i] = {content.x, top + 18 + 6, content.width, kMeterHeight};
                bottom = top - kRowGap;
            }
            const double cpuTop = content.y + kHeaderHeight + kRowGap;
            layoutCpuHeader({content.x, cpuTop, content.width});
            m_bars = {content.x, cpuTop + 34, content.width, bottom - (cpuTop + 34)};
            break;
        }
        }
    }

    void paint(ui::Painter &painter) override
    {
        for (size_t i = 0; i < m_meterRects.size() && i < m_fractions.size(); ++i)
            drawMeter(painter, m_meterRects[i], m_fractions[i], accent());

        const size_t count = SystemStats::kHistory;
        const double width = (m_bars.width - kBarGap * double(count - 1)) / double(count);
        if (width <= 0 || m_bars.height <= 0)
            return;
        // The newest at the trailing edge; the columns before any reading stay empty.
        const size_t first = count - std::min(count, m_history.size());
        for (size_t i = first; i < count; ++i) {
            const double load = m_history[i - first];
            const double height = std::max(2.0, std::round(m_bars.height * load));
            const bool newest = i + 1 == count;
            painter.fillRoundedRect({m_bars.x + (width + kBarGap) * double(i), m_bars.bottom() - height, width, height},
                                    std::min(2.0, width / 2), newest ? accent() : accent().withAlpha(0.7));
        }
    }

private:
    struct Meter {
        ui::Label *name = nullptr;
        ui::Label *value = nullptr;
    };

    struct Band {
        double x = 0;
        double y = 0;
        double width = 0;
    };

    void layoutCpuHeader(const Band &band)
    {
        m_cpuLabel->setGeometry({band.x, band.y + 8, band.width / 2, 18});
        m_cpuValue->setGeometry({band.x + band.width / 2, band.y, band.width / 2, 28});
    }

    ui::Label *m_cpuLabel;
    ui::Label *m_cpuValue;
    ui::Label *m_title = nullptr;
    ui::Label *m_uptime = nullptr;
    ui::Label *m_networkName = nullptr;
    ui::Label *m_networkValue = nullptr;
    std::vector<Meter> m_meters;
    std::vector<ui::RectF> m_meterRects;
    std::vector<double> m_fractions;
    std::vector<double> m_history;
    ui::RectF m_bars;
};

} // namespace

std::unique_ptr<WidgetView> createSystemMonitorWidget(WidgetSize size, const WidgetData &data)
{
    return std::make_unique<SystemMonitorWidget>(size, data);
}

} // namespace cutefish::shell

// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/widget_view.h"

#include <algorithm>
#include <cmath>

#include "ui/color_provider.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/path.h"
#include "ui/theme.h"

namespace cutefish::shell {

using namespace widget_metrics;

WidgetView::WidgetView(WidgetKind kind, WidgetSize size, const WidgetData &data)
    : m_kind(kind)
    , m_size(size)
    , m_data(data)
{
    const base::Size pixels = widgetPixelSize(size);
    setGeometry({0, 0, double(pixels.width()), double(pixels.height())});
}

ui::RectF WidgetView::contentRect() const
{
    const ui::RectF bounds = localRect();
    return {double(kPadding), double(kPadding), bounds.width - 2 * kPadding, bounds.height - 2 * kPadding};
}

ui::Label *WidgetView::addText(double fontSize, int weight, ui::ColorId color)
{
    auto *label = addChild<ui::Label>();
    label->setFontSize(fontSize);
    label->setWeight(weight);
    label->setColor(color);
    label->setFadesWhenDisabled(false);
    label->setElide(ui::Label::Elide::Right);
    label->setFontFeatures({{"tnum", 1}});
    return label;
}

ui::Color WidgetView::accent()
{
    return ui::Theme::current().highlight;
}

ui::Color WidgetView::track()
{
    return ui::color(ui::ColorId::SliderTrack);
}

void WidgetView::drawRing(ui::Painter &painter, ui::PointF center, double radius, double width, double fraction,
                          ui::Color color)
{
    const ui::RectF box {center.x - radius, center.y - radius, 2 * radius, 2 * radius};
    ui::Path circle;
    circle.arcTo(box, 90, -360);
    painter.strokePath(circle, track(), width);
    fraction = std::clamp(fraction, 0.0, 1.0);
    if (fraction <= 0)
        return;
    ui::Path arc;
    arc.arcTo(box, 90, -360 * fraction);
    painter.strokePath(arc, color, width);
}

void WidgetView::drawMeter(ui::Painter &painter, const ui::RectF &rect, double fraction, ui::Color color)
{
    const double radius = rect.height / 2;
    painter.fillRoundedRect(rect, radius, track());
    const double width = rect.width * std::clamp(fraction, 0.0, 1.0);
    if (width <= 0)
        return;
    painter.fillRoundedRect({rect.x, rect.y, std::max(width, rect.height), rect.height}, radius, color);
}

std::unique_ptr<WidgetView> createWidgetView(WidgetKind kind, WidgetSize size, const WidgetData &data)
{
    switch (kind) {
    case WidgetKind::Clock:
        return createClockWidget(size, data);
    case WidgetKind::Calendar:
        return createCalendarWidget(size, data);
    case WidgetKind::Battery:
        return createBatteryWidget(size, data);
    case WidgetKind::SystemMonitor:
        return createSystemMonitorWidget(size, data);
    case WidgetKind::Photos:
        return createPhotoWidget(size, data);
    }
    return nullptr;
}

} // namespace cutefish::shell

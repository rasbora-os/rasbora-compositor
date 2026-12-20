// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_WIDGET_VIEW_H_
#define CUTEFISH_SHELL_WIDGETS_WIDGET_VIEW_H_

#include <chrono>
#include <memory>
#include <string>

#include "shell/widgets/widget_catalog.h"
#include "ui/color_id.h"
#include "ui/geometry.h"
#include "ui/view.h"

namespace cutefish::ui {
class Label;
class Painter;
} // namespace cutefish::ui

namespace cutefish::shell {

class BatterySource;
class PhotoLibrary;
class SystemStats;

// What the widgets show, shared by all of them; null sources show nothing.
struct WidgetData {
    std::chrono::system_clock::time_point now;
    bool twentyFourHour = true;
    const SystemStats *stats = nullptr;
    const BatterySource *batteries = nullptr;
    const PhotoLibrary *photos = nullptr;
};

// A widget's content over the glass its window draws, sized to its
// WidgetSize. Text sits at the widget's padding.
class WidgetView : public ui::View
{
public:
    WidgetView(WidgetKind kind, WidgetSize size, const WidgetData &data);

    WidgetKind kind() const { return m_kind; }
    WidgetSize widgetSize() const { return m_size; }

    // Reads the data again.
    virtual void refresh() = 0;

protected:
    const WidgetData &data() const { return m_data; }
    // The content box, inside the padding.
    ui::RectF contentRect() const;

    // Figures of one width, so numbers that change do not shift.
    ui::Label *addText(double fontSize, int weight, ui::ColorId color);

    static ui::Color accent();
    static ui::Color track();
    // A ring that fills clockwise from twelve o'clock.
    static void drawRing(ui::Painter &painter, ui::PointF center, double radius, double width, double fraction,
                         ui::Color color);
    // A pill that fills from the left.
    static void drawMeter(ui::Painter &painter, const ui::RectF &rect, double fraction, ui::Color color);

private:
    WidgetKind m_kind;
    WidgetSize m_size;
    const WidgetData &m_data;
};

std::unique_ptr<WidgetView> createWidgetView(WidgetKind kind, WidgetSize size, const WidgetData &data);

std::unique_ptr<WidgetView> createClockWidget(WidgetSize size, const WidgetData &data);
std::unique_ptr<WidgetView> createCalendarWidget(WidgetSize size, const WidgetData &data);
std::unique_ptr<WidgetView> createBatteryWidget(WidgetSize size, const WidgetData &data);
std::unique_ptr<WidgetView> createSystemMonitorWidget(WidgetSize size, const WidgetData &data);
std::unique_ptr<WidgetView> createPhotoWidget(WidgetSize size, const WidgetData &data);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_WIDGET_VIEW_H_

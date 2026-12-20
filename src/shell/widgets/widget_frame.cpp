// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/widget_frame.h"

#include <cmath>

#include "shell/widgets/widget_view.h"
#include "ui/color_provider.h"
#include "ui/event.h"
#include "ui/painter.h"

namespace cutefish::shell {

namespace {

// Drawn over the widget, so a child after it.
class RemoveBadge final : public ui::View
{
protected:
    void paint(ui::Painter &painter) override
    {
        const ui::RectF bounds = localRect();
        painter.fillEllipse(bounds, ui::color(ui::ColorId::Separator));
        painter.fillEllipse({bounds.x + 1, bounds.y + 1, bounds.width - 2, bounds.height - 2},
                            ui::color(ui::ColorId::Background));
        const double bar = std::round(bounds.width * 0.45);
        painter.fillRoundedRect({bounds.x + (bounds.width - bar) / 2, bounds.y + bounds.height / 2 - 1, bar, 2}, 1,
                                ui::color(ui::ColorId::Text));
    }
};

} // namespace

WidgetFrame::WidgetFrame(std::unique_ptr<WidgetView> content)
    : m_content(content.get())
{
    addChild(std::move(content));
    m_badge = addChild<RemoveBadge>();
    m_badge->setVisible(false);
}

base::Rect WidgetFrame::widgetRect() const
{
    const base::Size size = widgetPixelSize(m_content->widgetSize());
    return base::Rect(kOutset, kOutset, size.width(), size.height());
}

base::Rect WidgetFrame::badgeRect() const
{
    // Centred a little inside the widget's corner, along its curve.
    const int diameter = int(kBadgeDiameter);
    const int origin = kOutset + 4 - diameter / 2;
    return base::Rect(origin, origin, diameter, diameter);
}

void WidgetFrame::setEditing(bool editing)
{
    if (m_editing == editing)
        return;
    m_editing = editing;
    m_badge->setVisible(editing);
}

void WidgetFrame::layout()
{
    const base::Rect rect = widgetRect();
    m_content->setGeometry({double(rect.x()), double(rect.y()), double(rect.width()), double(rect.height())});
    const base::Rect badge = badgeRect();
    m_badge->setGeometry({double(badge.x()), double(badge.y()), double(badge.width()), double(badge.height())});
}

void WidgetFrame::paint(ui::Painter &painter)
{
    if (onPainted)
        onPainted();
}

void WidgetFrame::pointerPress(const ui::PointerEvent &event)
{
    if (event.button == ui::MouseButton::Right) {
        if (onContextMenu)
            onContextMenu(event.position);
        return;
    }
    if (event.button != ui::MouseButton::Left)
        return;
    const base::Rect badge = badgeRect();
    m_pressedBadge = m_editing
            && ui::RectF {double(badge.x()), double(badge.y()), double(badge.width()), double(badge.height())}.contains(
                    event.position);
    m_pressed = true;
    m_dragging = false;
    m_pressPosition = event.position;
}

void WidgetFrame::pointerMove(const ui::PointerEvent &event)
{
    if (!m_pressed || m_pressedBadge)
        return;
    const double dx = event.position.x - m_pressPosition.x;
    const double dy = event.position.y - m_pressPosition.y;
    if (!m_dragging && std::hypot(dx, dy) < kDragThreshold)
        return;
    m_dragging = true;
    const base::Point delta(int(std::lround(dx)), int(std::lround(dy)));
    if (delta != base::Point() && onDragMoved)
        onDragMoved(delta);
}

void WidgetFrame::pointerRelease(const ui::PointerEvent &event)
{
    if (!m_pressed || event.button != ui::MouseButton::Left)
        return;
    m_pressed = false;
    if (m_dragging) {
        m_dragging = false;
        if (onDropped)
            onDropped();
        return;
    }
    if (m_pressedBadge) {
        const base::Rect badge = badgeRect();
        const bool inside = ui::RectF {double(badge.x()), double(badge.y()), double(badge.width()),
                                       double(badge.height())}
                                    .contains(event.position);
        if (inside && onRemoveClicked)
            onRemoveClicked();
        return;
    }
    if (!m_editing && onClicked)
        onClicked();
}

} // namespace cutefish::shell

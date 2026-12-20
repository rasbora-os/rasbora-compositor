// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_WIDGET_FRAME_H_
#define CUTEFISH_SHELL_WIDGETS_WIDGET_FRAME_H_

#include <functional>
#include <memory>

#include "base/geometry.h"
#include "ui/view.h"

namespace cutefish::shell {

class WidgetView;

// A widget window's root: the widget, inset by room for the remove button
// that edit mode shows over its corner. A press that moves drags it.
class WidgetFrame : public ui::View
{
public:
    // Around the widget on every side.
    static constexpr int kOutset = 10;
    static constexpr double kBadgeDiameter = 22;
    // Past this many pixels a press is a drag.
    static constexpr double kDragThreshold = 4;

    explicit WidgetFrame(std::unique_ptr<WidgetView> content);

    WidgetView *content() const { return m_content; }
    // In the frame's coordinates.
    base::Rect widgetRect() const;
    base::Rect badgeRect() const;

    void setEditing(bool editing);
    bool isEditing() const { return m_editing; }

    bool acceptsPointer() const override { return true; }

    // By how much the window moves to stay under the pointer.
    std::function<void(base::Point delta)> onDragMoved;
    std::function<void()> onDropped;
    std::function<void()> onClicked;
    std::function<void()> onRemoveClicked;
    std::function<void(ui::PointF position)> onContextMenu;
    // Before each paint, so the window's glass follows the theme.
    std::function<void()> onPainted;

protected:
    void layout() override;
    void paint(ui::Painter &painter) override;
    void pointerPress(const ui::PointerEvent &event) override;
    void pointerMove(const ui::PointerEvent &event) override;
    void pointerRelease(const ui::PointerEvent &event) override;

private:
    WidgetView *m_content;
    ui::View *m_badge;
    bool m_editing = false;
    bool m_pressed = false;
    bool m_dragging = false;
    bool m_pressedBadge = false;
    ui::PointF m_pressPosition;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_WIDGET_FRAME_H_

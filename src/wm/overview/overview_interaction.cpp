// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <linux/input-event-codes.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "wm/overview/overview_controller.h"
#include "wm/overview/overview_geometry.h"

#include "input/cursor_shape.h"
#include "input/seat.h"
#include "wm/desks/desk.h"
#include "wm/mru_window_tracker.h"
#include "wm/overview/overview_layout.h"
#include "wm/toplevel_event_handler.h"
#include "wm/window.h"
#include "wm/window_manager.h"
#include "wm/window_state.h"

namespace cutefish::wm {

OverviewController::Hit OverviewController::hitTest(const base::PointF &location) const
{
    Hit hit;
    if (!isActive())
        return hit;
    const auto aboveDesk = [](const Window *window) {
        return window && layerFor(window) > StackingLayer::AlwaysOnTop
                && layerFor(window) != StackingLayer::AboveDock;
    };
    if (aboveDesk(m_manager->windowAt(location)) || aboveDesk(m_manager->frameAt(location))) {
        hit.type = Hit::Type::Panel;
        return hit;
    }
    const bool moving = m_state != State::Shown && m_node;
    const double progress = moving ? std::clamp(m_node->progress(), 0.0, 1.0) : 1;
    for (size_t bar = 0; bar < m_bars.size(); ++bar) {
        const auto &candidate = m_bars[bar];
        const base::PointF onBar =
                location - base::PointF(0, scene::OverviewDeskBarNode::slideOffset(candidate, progress));
        if (!containsWithEdges(candidate.bounds, onBar))
            continue;
        hit.bar = int(bar);
        for (size_t desk = 0; desk < candidate.desks.size(); ++desk) {
            const base::RectF &bounds = candidate.desks[desk].bounds;
            if (containsWithEdges(bounds, onBar)) {
                const bool close = m_dragged < 0 && canCloseDesks()
                        && containsWithEdges(scene::OverviewDeskBarNode::closeButtonRect(bounds), onBar);
                hit.type = close ? Hit::Type::DeskClose : Hit::Type::Desk;
                hit.index = int(desk);
                return hit;
            }
        }
        hit.type = containsWithEdges(candidate.newDesk, onBar) ? Hit::Type::NewDesk : Hit::Type::Bar;
        return hit;
    }
    for (int index = int(m_items.size()) - 1; index >= 0; --index) {
        const Item &item = m_items[index];
        if (index == m_dragged)
            continue;
        const base::RectF bounds = moving
                ? m_node->presentedRect(index, progress, m_node->clockTime())
                : item.bounds;
        if (containsWithEdges(bounds, location)) {
            hit.type = Hit::Type::Item;
            hit.index = index;
            return hit;
        }
    }
    return hit;
}

void OverviewController::setHover(const Hit &hit)
{
    m_hovered = hit.type == Hit::Type::Item && m_state == State::Shown ? hit.index : -1;
    const bool onBar = hit.type == Hit::Type::Desk || hit.type == Hit::Type::DeskClose
            || hit.type == Hit::Type::NewDesk;
    m_barHover = onBar ? hit : Hit();
    if (m_hovered >= 0)
        m_selected = -1;
    updateChrome();
}

void OverviewController::press(const Hit &hit, const base::PointF &location,
                               std::optional<int32_t> touch)
{
    m_press = Press {hit, location, touch};
    updateChrome();
}

void OverviewController::move(const base::PointF &location)
{
    m_pointer = location;
    if (m_press && m_dragged < 0 && m_press->hit.type == Hit::Type::Item
        && m_state == State::Shown && distance(location, m_press->location) >= kDragThreshold) {
        m_dragged = m_press->hit.index;
        const base::RectF &bounds = m_items[m_dragged].bounds;
        const base::PointF grab = m_press->location - bounds.topLeft();
        m_dragOffset = base::PointF(std::clamp(grab.x(), 0.0, bounds.width()),
                               std::clamp(grab.y(), 0.0, bounds.height()));
        m_hovered = -1;
    }
    if (m_press && m_dragged < 0 && !m_deskDrag && m_press->hit.type == Hit::Type::Desk
        && m_state == State::Shown && m_manager->desks()->desks().size() > 1
        && distance(location, m_press->location) >= kDragThreshold) {
        const Hit &hit = m_press->hit;
        if (hit.bar >= 0 && hit.bar < int(m_bars.size()) && hit.index >= 0
            && hit.index < int(m_bars[size_t(hit.bar)].desks.size())) {
            const base::RectF &bounds = m_bars[size_t(hit.bar)].desks[size_t(hit.index)].bounds;
            m_deskDrag = DeskDrag {hit.bar, m_barDesks[size_t(hit.bar)][size_t(hit.index)],
                                   m_press->location.x() - bounds.x(), hit.index};
            m_barHover = {};
        }
    }
    if (m_deskDrag) {
        buildBars();
        updateChrome();
        return;
    }
    if (m_dragged < 0) {
        setHover(hitTest(location));
        return;
    }
    m_node->setDragged(m_dragged, draggedBounds(location));
    updateChrome();
}

base::RectF OverviewController::draggedBounds(const base::PointF &location) const
{
    const Item &item = m_items[m_dragged];
    const base::SizeF full = item.bounds.size();
    base::SizeF size = full;
    for (size_t index = 0; index < m_bars.size(); ++index) {
        const auto &bar = m_bars[index];
        if (!bar.output.contains(location.toPoint()) || full.isEmpty())
            continue;
        const double barHeight = bar.bounds.height();
        const double start = item.bounds.top() + m_dragOffset.y();
        const double reach = start - bar.bounds.bottom();
        const double distance = std::max(0.0, location.y() - bar.bounds.bottom());
        if (distance >= reach && reach > 0)
            break;
        const base::SizeF window = item.window->bounds().size();
        base::SizeF onBar = window * (barHeight / std::max(1, bar.output.height()));
        const double minimum = barHeight * kMinimumSideOnBar;
        const double shorter = std::min(onBar.width(), onBar.height());
        if (shorter > 0 && shorter < minimum)
            onBar = onBar * (minimum / shorter);
        if (onBar.width() > full.width())
            onBar = full;
        const double t = reach > 0 ? 1 - distance / reach : 1;
        size = full + (onBar - full) * t;
        break;
    }
    const base::PointF grab(m_dragOffset.x() / full.width(), m_dragOffset.y() / full.height());
    return base::RectF(location - base::PointF(grab.x() * size.width(), grab.y() * size.height()), size);
}

void OverviewController::release(const base::PointF &location)
{
    if (!m_press)
        return;
    const Press press = *m_press;
    m_press.reset();
    updateChrome();
    if (m_deskDrag) {
        dropDesk();
        return;
    }
    if (m_dragged >= 0) {
        drop(location);
        return;
    }
    const Hit over = hitTest(location);
    if (press.hit.type != Hit::Type::Item
        && (over.type != press.hit.type || over.index != press.hit.index
            || over.bar != press.hit.bar))
        return;
    DesksController *desks = m_manager->desks();
    switch (press.hit.type) {
    case Hit::Type::Item:
        activateItem(press.hit.index);
        break;
    case Hit::Type::Desk:
        if (press.hit.bar < int(m_barDesks.size())
            && press.hit.index < int(m_barDesks[press.hit.bar].size())) {
            Desk *desk = m_barDesks[press.hit.bar][press.hit.index];
            if (!desk || desk == desks->activeDesk()) {
                exit();
                break;
            }
            desks->activateDesk(desk, DesksSwitchSource::MiniViewButton);
            if (!desks->animation()) {
                exit();
                break;
            }
            m_node->setContentHidden(true);
            leave(nullptr);
        }
        break;
    case Hit::Type::DeskClose:
        if (canCloseDesks() && press.hit.bar < int(m_barDesks.size())
            && press.hit.index < int(m_barDesks[press.hit.bar].size())) {
            if (Desk *desk = m_barDesks[press.hit.bar][press.hit.index])
                desks->removeDesk(desk, DesksCreationRemovalSource::Button);
        }
        setHover(hitTest(location));
        break;
    case Hit::Type::NewDesk:
        if (desks->canCreateDesks())
            desks->newDesk(DesksCreationRemovalSource::Button);
        break;
    case Hit::Type::Panel:
        break;
    case Hit::Type::Bar:
    case Hit::Type::None:
        exit();
        break;
    }
}

void OverviewController::cancelPress()
{
    m_press.reset();
    if (m_deskDrag) {
        m_deskDrag.reset();
        buildBars();
    }
    if (m_dragged < 0) {
        updateChrome();
        return;
    }
    m_dragged = -1;
    if (m_node)
        rebuild(true);
}

void OverviewController::dropDesk()
{
    const DeskDrag drag = *m_deskDrag;
    m_deskDrag.reset();
    DesksController *desks = m_manager->desks();
    const int from = desks->deskIndex(drag.desk);
    if (from >= 0 && drag.target >= 0)
        desks->reorderDesk(from, drag.target);
    buildBars();
    updateChrome();
}

void OverviewController::drop(const base::PointF &location)
{
    Window *window = m_items[m_dragged].window;
    m_dragged = -1;
    const Hit target = hitTest(location);
    DesksController *desks = m_manager->desks();
    Desk *desk = nullptr;
    if ((target.type == Hit::Type::Desk || target.type == Hit::Type::DeskClose)
        && target.bar < int(m_barDesks.size())
        && target.index < int(m_barDesks[target.bar].size()))
        desk = m_barDesks[target.bar][target.index];
    else if (target.type == Hit::Type::NewDesk && desks->canCreateDesks())
        desk = desks->newDesk(DesksCreationRemovalSource::Button);
    if (!desk || desk == desks->activeDesk()
        || !desks->moveWindowFromActiveDeskTo(window, desk)) {
        rebuild(true);
    }
    setHover(hitTest(location));
}

void OverviewController::activateItem(int index)
{
    if (index < 0 || index >= int(m_items.size()))
        return;
    exit(m_items[index].window);
}

void OverviewController::moveSelection(int dx, int dy)
{
    if (m_items.empty())
        return;
    const int from = m_selected >= 0 ? m_selected : m_hovered;
    if (from < 0) {
        Window *active = m_manager->activation()->activeWindow();
        m_selected = int(m_items.size()) - 1;
        for (size_t index = 0; index < m_items.size(); ++index) {
            if (m_items[index].window == active)
                m_selected = int(index);
        }
        m_hovered = -1;
        updateChrome();
        return;
    }
    const base::PointF centre = m_items[from].bounds.center();
    int best = -1;
    double bestScore = 0;
    for (int index = 0; index < int(m_items.size()); ++index) {
        if (index == from)
            continue;
        const base::PointF d = m_items[index].bounds.center() - centre;
        const double along = d.x() * dx + d.y() * dy;
        if (along <= 1)
            continue;
        const double across = std::abs(d.x() * dy - d.y() * dx);
        const double score = along + 2 * across;
        if (best < 0 || score < bestScore) {
            best = index;
            bestScore = score;
        }
    }
    if (best >= 0) {
        m_selected = best;
        m_hovered = -1;
        updateChrome();
    }
}

bool OverviewController::onPointerMotion(input::Timestamp timestamp, const base::PointF &location)
{
    m_pointer = location;
    if (!capturesInput())
        return m_next && m_next->onPointerMotion(timestamp, location);
    const Hit hit = hitTest(location);
    if (hit.type == Hit::Type::Panel && !m_press) {
        if (m_pointerTaken) {
            releasePointer();
            setHover({});
        }
        return m_next && m_next->onPointerMotion(timestamp, location);
    }
    m_manager->pointerMoved(location);
    takePointer();
    if (!m_press || !m_press->touch)
        move(location);
    return true;
}

bool OverviewController::onPointerButton(input::Timestamp timestamp, const base::PointF &location,
                                         uint32_t evdevButton, bool pressed)
{
    if (!pressed) {
        if (!m_buttons.erase(evdevButton))
            return m_next && m_next->onPointerButton(timestamp, location, evdevButton, pressed);
        if (evdevButton == BTN_LEFT && m_press && !m_press->touch)
            release(location);
        return true;
    }
    if (!capturesInput())
        return m_next && m_next->onPointerButton(timestamp, location, evdevButton, pressed);
    const Hit hit = hitTest(location);
    if (hit.type == Hit::Type::Panel && !m_press)
        return m_next && m_next->onPointerButton(timestamp, location, evdevButton, pressed);
    m_buttons.insert(evdevButton);
    takePointer();
    if (evdevButton == BTN_LEFT && !m_press && acceptsPresses())
        press(hit, location, std::nullopt);
    return true;
}

bool OverviewController::onPointerAxis(input::Timestamp timestamp, const base::PointF &location,
                                       const base::PointF &offset, bool discrete)
{
    if (!capturesInput() || hitTest(location).type == Hit::Type::Panel)
        return m_next && m_next->onPointerAxis(timestamp, location, offset, discrete);
    return true;
}

bool OverviewController::onPointerAxisStop(input::Timestamp timestamp, const base::PointF &location)
{
    if (!capturesInput() || hitTest(location).type == Hit::Type::Panel)
        return m_next && m_next->onPointerAxisStop(timestamp, location);
    return true;
}

bool OverviewController::onKey(input::Timestamp timestamp, uint32_t evdevCode, bool pressed)
{
    if (!pressed) {
        if (!m_keys.erase(evdevCode))
            return m_next && m_next->onKey(timestamp, evdevCode, pressed);
        return true;
    }
    if (!capturesInput())
        return m_next && m_next->onKey(timestamp, evdevCode, pressed);
    m_keys.insert(evdevCode);
    switch (evdevCode) {
    case KEY_ESC:
        exit();
        break;
    case KEY_ENTER:
    case KEY_KPENTER:
    case KEY_SPACE:
        if (acceptsPresses())
            activateItem(m_selected >= 0 ? m_selected : m_hovered);
        break;
    case KEY_LEFT:
        moveSelection(-1, 0);
        break;
    case KEY_RIGHT:
        moveSelection(1, 0);
        break;
    case KEY_UP:
        moveSelection(0, -1);
        break;
    case KEY_DOWN:
        moveSelection(0, 1);
        break;
    default:
        break;
    }
    return true;
}

bool OverviewController::onSecureKey(input::Timestamp timestamp, uint32_t evdevCode, bool pressed)
{
    return m_next && m_next->onSecureKey(timestamp, evdevCode, pressed);
}

bool OverviewController::onTouchDown(input::Timestamp timestamp, int32_t id,
                                     const base::PointF &location)
{
    if (!capturesInput())
        return m_next && m_next->onTouchDown(timestamp, id, location);
    const Hit hit = hitTest(location);
    if (hit.type == Hit::Type::Panel)
        return m_next && m_next->onTouchDown(timestamp, id, location);
    m_touches.insert(id);
    if (!m_press && acceptsPresses()) {
        m_touchLocation = location;
        press(hit, location, id);
    }
    return true;
}

bool OverviewController::onTouchMotion(input::Timestamp timestamp, int32_t id,
                                       const base::PointF &location)
{
    if (!m_touches.count(id))
        return m_next && m_next->onTouchMotion(timestamp, id, location);
    if (m_press && m_press->touch == id) {
        m_touchLocation = location;
        move(location);
    }
    return true;
}

bool OverviewController::onTouchUp(input::Timestamp timestamp, int32_t id)
{
    if (!m_touches.erase(id))
        return m_next && m_next->onTouchUp(timestamp, id);
    if (m_press && m_press->touch == id)
        release(m_touchLocation);
    return true;
}

void OverviewController::onTouchCancel(input::Timestamp timestamp)
{
    m_touches.clear();
    if (m_press && m_press->touch)
        cancelPress();
    if (m_next)
        m_next->onTouchCancel(timestamp);
}

} // namespace cutefish::wm

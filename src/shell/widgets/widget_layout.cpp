// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/widget_layout.h"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "base/settings.h"

namespace cutefish::shell {

using namespace widget_metrics;

static constexpr int kFileVersion = 1;

static bool overlaps(WidgetCell a, WidgetSpan aSpan, WidgetCell b, WidgetSpan bSpan)
{
    return a.column < b.column + bSpan.columns && b.column < a.column + aSpan.columns
            && a.row < b.row + bSpan.rows && b.row < a.row + aSpan.rows;
}

WidgetLayout::WidgetLayout(std::string path)
    : m_path(std::move(path))
{
    load();
}

const PlacedWidget *WidgetLayout::widget(int id) const
{
    const auto it = std::find_if(m_widgets.begin(), m_widgets.end(),
                                 [id](const PlacedWidget &widget) { return widget.id == id; });
    return it != m_widgets.end() ? &*it : nullptr;
}

WidgetSpan WidgetLayout::grid(const base::Rect &area)
{
    // The last cell needs no gap after it.
    const auto count = [](int length) { return std::max(0, (length - kMargin + kGap) / kStride); };
    return {count(area.width()), count(area.height())};
}

base::Rect WidgetLayout::rect(const base::Rect &area, WidgetCell cell, WidgetSize size)
{
    return base::Rect(base::Point(area.x() + kMargin + cell.column * kStride, area.y() + kMargin + cell.row * kStride),
                      widgetPixelSize(size));
}

WidgetCell WidgetLayout::nearestCell(const base::Rect &area, base::Point point, WidgetSize size)
{
    const WidgetSpan cells = grid(area);
    const WidgetSpan span = widgetSpan(size);
    const auto nearest = [](int offset, int count) {
        return std::clamp(int(std::lround(double(offset) / kStride)), 0, std::max(0, count));
    };
    return {nearest(point.x() - area.x() - kMargin, cells.columns - span.columns),
            nearest(point.y() - area.y() - kMargin, cells.rows - span.rows)};
}

bool WidgetLayout::isFree(const std::string &output, WidgetCell cell, WidgetSize size, const base::Rect &area,
                          int ignoredId) const
{
    const WidgetSpan cells = grid(area);
    const WidgetSpan span = widgetSpan(size);
    if (cell.column < 0 || cell.row < 0 || cell.column + span.columns > cells.columns
        || cell.row + span.rows > cells.rows)
        return false;
    return std::none_of(m_widgets.begin(), m_widgets.end(), [&](const PlacedWidget &other) {
        return other.id != ignoredId && other.output == output
                && overlaps(cell, span, other.cell, widgetSpan(other.size));
    });
}

std::optional<WidgetCell> WidgetLayout::freeCellNear(const std::string &output, WidgetCell wanted,
                                                     WidgetSize size, const base::Rect &area, int ignoredId) const
{
    const WidgetSpan cells = grid(area);
    std::optional<WidgetCell> best;
    int bestDistance = 0;
    for (int column = 0; column < cells.columns; ++column) {
        for (int row = 0; row < cells.rows; ++row) {
            const WidgetCell cell {column, row};
            if (!isFree(output, cell, size, area, ignoredId))
                continue;
            const int dx = column - wanted.column;
            const int dy = row - wanted.row;
            const int distance = dx * dx + dy * dy;
            if (!best || distance < bestDistance) {
                best = cell;
                bestDistance = distance;
            }
        }
    }
    return best;
}

std::optional<int> WidgetLayout::add(WidgetKind kind, WidgetSize size, const std::string &output,
                                     const base::Rect &area)
{
    const WidgetSpan cells = grid(area);
    for (int column = 0; column < cells.columns; ++column) {
        for (int row = 0; row < cells.rows; ++row) {
            if (!isFree(output, {column, row}, size, area, 0))
                continue;
            const int id = m_nextId++;
            m_widgets.push_back({id, kind, size, output, {column, row}});
            save();
            changed();
            return id;
        }
    }
    return std::nullopt;
}

void WidgetLayout::remove(int id)
{
    const auto it = std::find_if(m_widgets.begin(), m_widgets.end(),
                                 [id](const PlacedWidget &widget) { return widget.id == id; });
    if (it == m_widgets.end())
        return;
    m_widgets.erase(it);
    save();
    changed();
}

bool WidgetLayout::move(int id, const std::string &output, WidgetCell cell, const base::Rect &area)
{
    const auto it = std::find_if(m_widgets.begin(), m_widgets.end(),
                                 [id](const PlacedWidget &widget) { return widget.id == id; });
    if (it == m_widgets.end())
        return false;
    const std::optional<WidgetCell> free = freeCellNear(output, cell, it->size, area, id);
    if (!free)
        return false;
    if (it->output != output || it->cell != *free) {
        it->output = output;
        it->cell = *free;
        save();
    }
    // Even unmoved: the window the user dragged goes back to its cell.
    changed();
    return true;
}

void WidgetLayout::fit(const std::vector<std::string> &outputs, const std::string &primary,
                       const std::function<base::Rect(const std::string &output)> &areaOf)
{
    bool moved = false;
    for (PlacedWidget &widget : m_widgets) {
        if (std::find(outputs.begin(), outputs.end(), widget.output) == outputs.end()) {
            widget.output = primary;
            moved = true;
        }
    }
    // Earlier widgets keep their places; later ones make way.
    for (PlacedWidget &widget : m_widgets) {
        const base::Rect area = areaOf(widget.output);
        if (isFree(widget.output, widget.cell, widget.size, area, widget.id))
            continue;
        const std::optional<WidgetCell> free = freeCellNear(widget.output, widget.cell, widget.size, area, widget.id);
        // With no room it stays where it is, over the others or past the edge.
        if (free && *free != widget.cell) {
            widget.cell = *free;
            moved = true;
        }
    }
    if (moved)
        changed();
}

void WidgetLayout::load()
{
    const base::Settings settings(m_path);
    if (!settings.contains("General/Version")) {
        m_widgets = {{1, WidgetKind::Clock, WidgetSize::Small, {}, {0, 0}},
                     {2, WidgetKind::Calendar, WidgetSize::Small, {}, {1, 0}}};
        m_nextId = 3;
        return;
    }
    for (const std::string &group : settings.childGroups()) {
        if (group.rfind("Widget", 0) != 0)
            continue;
        const std::optional<WidgetKind> kind = widgetKindFromKey(settings.stringValue(group + "/Kind"));
        const std::optional<WidgetSize> size = widgetSizeFromKey(settings.stringValue(group + "/Size"));
        if (!kind || !size)
            continue;
        const std::vector<WidgetSize> &sizes = widgetSizes(*kind);
        if (std::find(sizes.begin(), sizes.end(), *size) == sizes.end())
            continue;
        PlacedWidget widget;
        widget.id = m_nextId++;
        widget.kind = *kind;
        widget.size = *size;
        widget.output = settings.stringValue(group + "/Output");
        widget.cell = {int(std::max<int64_t>(0, settings.intValue(group + "/Column"))),
                       int(std::max<int64_t>(0, settings.intValue(group + "/Row")))};
        m_widgets.push_back(std::move(widget));
    }
    std::stable_sort(m_widgets.begin(), m_widgets.end(), [](const PlacedWidget &a, const PlacedWidget &b) {
        return std::tie(a.cell.column, a.cell.row) < std::tie(b.cell.column, b.cell.row);
    });
}

void WidgetLayout::save() const
{
    base::Settings settings(m_path);
    for (const std::string &group : settings.childGroups()) {
        if (group.rfind("Widget", 0) == 0) {
            for (const std::string &key : settings.childKeys(group))
                settings.remove(group + "/" + key);
        }
    }
    settings.setValue("General/Version", kFileVersion);
    int index = 0;
    for (const PlacedWidget &widget : m_widgets) {
        const std::string group = "Widget" + std::to_string(++index);
        settings.setValue(group + "/Kind", widgetKey(widget.kind));
        settings.setValue(group + "/Size", widgetSizeKey(widget.size));
        settings.setValue(group + "/Output", widget.output);
        settings.setValue(group + "/Column", widget.cell.column);
        settings.setValue(group + "/Row", widget.cell.row);
    }
    settings.sync();
}

} // namespace cutefish::shell

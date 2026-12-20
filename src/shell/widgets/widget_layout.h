// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_WIDGET_LAYOUT_H_
#define CUTEFISH_SHELL_WIDGETS_WIDGET_LAYOUT_H_

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "base/geometry.h"
#include "base/signal.h"
#include "shell/widgets/widget_catalog.h"

namespace cutefish::shell {

struct WidgetCell {
    int column = 0;
    int row = 0;

    bool operator==(const WidgetCell &) const = default;
};

struct PlacedWidget {
    int id = 0;
    WidgetKind kind = WidgetKind::Clock;
    WidgetSize size = WidgetSize::Small;
    // By wl_output name; empty for the primary output.
    std::string output;
    WidgetCell cell;
};

// Where the widgets sit on each output's grid of cells, which starts at the
// work area's top-left corner. Kept in a settings file; a file that does not
// exist yet starts with a clock and a calendar.
class WidgetLayout
{
public:
    explicit WidgetLayout(std::string path);

    const std::string &path() const { return m_path; }
    const std::vector<PlacedWidget> &widgets() const { return m_widgets; }
    const PlacedWidget *widget(int id) const;

    // The cells that fit in a work area, whole.
    static WidgetSpan grid(const base::Rect &area);
    static base::Rect rect(const base::Rect &area, WidgetCell cell, WidgetSize size);
    // The cell a widget of `size` whose top-left corner is at `point` would
    // snap to, kept inside the grid.
    static WidgetCell nearestCell(const base::Rect &area, base::Point point, WidgetSize size);

    // At the first free place, down each column from the leading one; nullopt
    // with no room.
    std::optional<int> add(WidgetKind kind, WidgetSize size, const std::string &output, const base::Rect &area);
    void remove(int id);
    // To the free place nearest `cell`; false, and left where it was, with no
    // room.
    bool move(int id, const std::string &output, WidgetCell cell, const base::Rect &area);

    // Moves the widgets of outputs that are gone to the primary one, and any
    // that no longer fit their output to free places. Not written until the
    // next change, so a screen that comes back soon gets its widgets back.
    void fit(const std::vector<std::string> &outputs, const std::string &primary,
             const std::function<base::Rect(const std::string &output)> &areaOf);

    base::Signal<> changed;

private:
    void load();
    void save() const;
    bool isFree(const std::string &output, WidgetCell cell, WidgetSize size, const base::Rect &area,
                int ignoredId) const;
    std::optional<WidgetCell> freeCellNear(const std::string &output, WidgetCell wanted, WidgetSize size,
                                           const base::Rect &area, int ignoredId) const;

    std::string m_path;
    std::vector<PlacedWidget> m_widgets;
    int m_nextId = 1;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_WIDGET_LAYOUT_H_

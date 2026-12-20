// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_WIDGET_CATALOG_H_
#define CUTEFISH_SHELL_WIDGETS_WIDGET_CATALOG_H_

#include <optional>
#include <string>
#include <vector>

#include "base/geometry.h"

namespace cutefish::shell {

enum class WidgetKind {
    Clock,
    Calendar,
    Battery,
    SystemMonitor,
    Photos,
};

enum class WidgetSize {
    Small,
    Medium,
    Large,
};

namespace widget_metrics {

// A small widget is one cell; a medium one two cells and the gap across; a
// large one two by two.
inline constexpr int kCell = 164;
inline constexpr int kGap = 16;
inline constexpr int kStride = kCell + kGap;
// From the work area's top and leading edges to the first cell.
inline constexpr int kMargin = 24;
inline constexpr double kRadius = 22;
inline constexpr int kPadding = 16;
// A tile inset into the widget, concentric with its corners.
inline constexpr int kTileInset = 8;
inline constexpr double kTileRadius = kRadius - kTileInset;

} // namespace widget_metrics

// In cells of the grid.
struct WidgetSpan {
    int columns = 1;
    int rows = 1;
};

const std::vector<WidgetKind> &widgetKinds();
// Smallest first.
const std::vector<WidgetSize> &widgetSizes(WidgetKind kind);

WidgetSpan widgetSpan(WidgetSize size);
base::Size widgetPixelSize(WidgetSize size);

// Translated.
std::string widgetName(WidgetKind kind);
std::string widgetDescription(WidgetKind kind);
std::string widgetSizeName(WidgetSize size);
// A theme icon for the gallery's list.
std::string widgetIconName(WidgetKind kind);

// As the layout file spells them.
std::string widgetKey(WidgetKind kind);
std::optional<WidgetKind> widgetKindFromKey(const std::string &key);
std::string widgetSizeKey(WidgetSize size);
std::optional<WidgetSize> widgetSizeFromKey(const std::string &key);

// What a click on the widget opens.
struct WidgetTarget {
    // A desktop entry id, or empty.
    std::string application;
    // A Settings page, or empty.
    std::string settingsPage;
};
WidgetTarget widgetTarget(WidgetKind kind);

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_WIDGET_CATALOG_H_

// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/widget_catalog.h"

#include "base/i18n.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

const std::vector<WidgetKind> &widgetKinds()
{
    static const std::vector<WidgetKind> kinds {WidgetKind::Clock, WidgetKind::Calendar, WidgetKind::Battery,
                                                WidgetKind::SystemMonitor, WidgetKind::Photos};
    return kinds;
}

const std::vector<WidgetSize> &widgetSizes(WidgetKind kind)
{
    static const std::vector<WidgetSize> twoSizes {WidgetSize::Small, WidgetSize::Medium};
    static const std::vector<WidgetSize> threeSizes {WidgetSize::Small, WidgetSize::Medium, WidgetSize::Large};
    return kind == WidgetKind::SystemMonitor || kind == WidgetKind::Photos ? threeSizes : twoSizes;
}

WidgetSpan widgetSpan(WidgetSize size)
{
    switch (size) {
    case WidgetSize::Small:
        return {1, 1};
    case WidgetSize::Medium:
        return {2, 1};
    case WidgetSize::Large:
        return {2, 2};
    }
    return {1, 1};
}

base::Size widgetPixelSize(WidgetSize size)
{
    using namespace widget_metrics;
    const WidgetSpan span = widgetSpan(size);
    return base::Size(span.columns * kStride - kGap, span.rows * kStride - kGap);
}

std::string widgetName(WidgetKind kind)
{
    switch (kind) {
    case WidgetKind::Clock:
        return tr("Clock");
    case WidgetKind::Calendar:
        return tr("Calendar");
    case WidgetKind::Battery:
        return tr("Battery");
    case WidgetKind::SystemMonitor:
        return tr("System Monitor");
    case WidgetKind::Photos:
        return tr("Photos");
    }
    return {};
}

std::string widgetDescription(WidgetKind kind)
{
    switch (kind) {
    case WidgetKind::Clock:
        return tr("The time here and in other cities.");
    case WidgetKind::Calendar:
        return tr("Today's date and the month around it.");
    case WidgetKind::Battery:
        return tr("The charge of this computer and its connected devices.");
    case WidgetKind::SystemMonitor:
        return tr("Processor, memory, disk and network at a glance.");
    case WidgetKind::Photos:
        return tr("A picture from your Pictures folder, changing through the day.");
    }
    return {};
}

std::string widgetSizeName(WidgetSize size)
{
    switch (size) {
    case WidgetSize::Small:
        return tr("Small");
    case WidgetSize::Medium:
        return tr("Medium");
    case WidgetSize::Large:
        return tr("Large");
    }
    return {};
}

std::string widgetIconName(WidgetKind kind)
{
    switch (kind) {
    case WidgetKind::Clock:
        return "cutefish-clock";
    case WidgetKind::Calendar:
        return "office-calendar";
    case WidgetKind::Battery:
        return "preferences-system";
    case WidgetKind::SystemMonitor:
        return "utilities-system-monitor";
    case WidgetKind::Photos:
        return "camera-photo";
    }
    return {};
}

std::string widgetKey(WidgetKind kind)
{
    switch (kind) {
    case WidgetKind::Clock:
        return "clock";
    case WidgetKind::Calendar:
        return "calendar";
    case WidgetKind::Battery:
        return "battery";
    case WidgetKind::SystemMonitor:
        return "system-monitor";
    case WidgetKind::Photos:
        return "photos";
    }
    return {};
}

std::optional<WidgetKind> widgetKindFromKey(const std::string &key)
{
    for (WidgetKind kind : widgetKinds()) {
        if (widgetKey(kind) == key)
            return kind;
    }
    return std::nullopt;
}

std::string widgetSizeKey(WidgetSize size)
{
    switch (size) {
    case WidgetSize::Small:
        return "small";
    case WidgetSize::Medium:
        return "medium";
    case WidgetSize::Large:
        return "large";
    }
    return {};
}

std::optional<WidgetSize> widgetSizeFromKey(const std::string &key)
{
    for (WidgetSize size : {WidgetSize::Small, WidgetSize::Medium, WidgetSize::Large}) {
        if (widgetSizeKey(size) == key)
            return size;
    }
    return std::nullopt;
}

WidgetTarget widgetTarget(WidgetKind kind)
{
    switch (kind) {
    case WidgetKind::Clock:
        return {"cutefish-clock", {}};
    case WidgetKind::Calendar:
        return {"cutefish-calendar", {}};
    case WidgetKind::Battery:
        return {{}, "battery"};
    case WidgetKind::SystemMonitor:
        return {"cutefish-system-monitor", {}};
    case WidgetKind::Photos:
        // The picture shown opens instead.
        return {};
    }
    return {};
}

} // namespace cutefish::shell

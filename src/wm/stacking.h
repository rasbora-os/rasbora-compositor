// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_WM_STACKING_H_
#define CUTEFISH_WM_STACKING_H_

#include "wm/types.h"

namespace cutefish::wm {

class Window;

// No raise or activation may move a window out of the layer its role puts it in.
enum class StackingLayer {
    Desktop = 0,
    Widget = 1,
    Normal = 2,
    AlwaysOnTop = 3,
    DesktopPopup = 4,
    // A panel's popup that the panel draws over, such as the Control Center
    // whose frost reaches behind the top bar.
    UnderPanel = 5,
    Panel = 6,
    Launchpad = 7,
    Dock = 8,
    AboveDock = 9,
    Notification = 10,
    Osd = 11,
    Picker = 12,
    Capture = 13,
};

// A panel whose behavior is WindowsCanCover drops into the normal layer.
StackingLayer layerFor(WindowRole role, PanelBehavior behavior);
StackingLayer layerFor(const Window *window);

} // namespace cutefish::wm

#endif // CUTEFISH_WM_STACKING_H_

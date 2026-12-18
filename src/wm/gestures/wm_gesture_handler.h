// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE.chromium file.
//
// Upstream: chromium/src/ash/wm/gestures/wm_gesture_handler.h
// Revision: 8abbac30b9cf2fe976422c58c000c94685648b65

#ifndef CUTEFISH_WM_GESTURES_WM_GESTURE_HANDLER_H_
#define CUTEFISH_WM_GESTURES_WM_GESTURE_HANDLER_H_

#include <functional>

#include "input/gesture_filter.h"

namespace cutefish::wm {

class DesksController;
class OverviewController;
class ShowDesktopController;

class WmGestureHandler : public input::GestureFilter
{
public:
    static constexpr uint32_t kDeskSwitchFingers = 3;
    static constexpr uint32_t kLaxSwipeFingers = 4;

    static constexpr uint32_t kPinchFingers = 4;

    // The fingers' distance to the begin's, past which a pinch or a spread counts.
    static constexpr double kPinchInScale = 0.75;
    static constexpr double kSpreadOutScale = 1.3;

    static constexpr double kContinuousGestureMoveThresholdMm = 2;

    static constexpr double kCatchUpTravelRatio = 2;

    static constexpr double kSwipeLengthPerDeskMm = 80;

    static constexpr double kOverviewSwipeLengthMm = 50;

    // libinput's unaccelerated touchpad unit is a thousandth of an inch scaled by 0.9 * 0.2968.
    static constexpr double kMmPerUnacceleratedUnit = 25.4 / 1000 / (0.9 * 0.2968);

    // An empty `dragging` means never. Without `overview`, vertical swipes do nothing.
    explicit WmGestureHandler(DesksController *desks, std::function<bool()> dragging = {},
                              OverviewController *overview = nullptr);

    // The fingers whose swipe switches desks and shows the overview: three or four.
    void setSwipeFingers(uint32_t fingers);
    uint32_t swipeFingers() const { return m_swipeFingers; }

    // Four fingers pinched in open the launchpad and spread out show the desktop, each undoing the
    // other.
    struct PinchActions {
        std::function<bool()> launchpadShown;
        std::function<void()> showLaunchpad;
        std::function<void()> hideLaunchpad;
    };
    void setPinchActions(PinchActions actions) { m_pinchActions = std::move(actions); }
    void setShowDesktop(ShowDesktopController *showDesktop) { m_showDesktop = showDesktop; }

    // Runs before the swipe moves anything, so its first frame does not meet an idle GPU.
    void setWarmUp(std::function<void()> warmUp) { m_warmUp = std::move(warmUp); }

    bool claimGesture(input::Timestamp timestamp, input::GestureType type,
                      uint32_t fingers) override;
    void onGestureUpdate(input::Timestamp timestamp, const input::GestureUpdate &update) override;
    void onGestureEnd(input::Timestamp timestamp, bool cancelled) override;

private:
    double catchUp(double delta);
    double overviewProgress(double deltaMm) const;
    void pinchIn();
    void spreadOut();

    struct ScrollData {
        // In millimetres.
        double scrollX = 0;
        double scrollY = 0;
        bool horizontalContinuousGestureStarted = false;
        bool verticalContinuousGestureStarted = false;
        // The vertical swipe is a downward one from the desk, which shows one application.
        bool exposeStarted = false;
        double owed = 0;
        double owedTravel = 0;
        double timeMs = 0;
        bool ignored = false;
    };

    DesksController *m_desks = nullptr;
    std::function<bool()> m_dragging;
    OverviewController *m_overview = nullptr;
    std::function<void()> m_warmUp;
    ScrollData m_scroll;

    struct PinchData {
        bool active = false;
        bool ignored = false;
        double scale = 1;
    };

    uint32_t m_swipeFingers = kDeskSwitchFingers;
    PinchActions m_pinchActions;
    ShowDesktopController *m_showDesktop = nullptr;
    PinchData m_pinch;
};

} // namespace cutefish::wm

#endif // CUTEFISH_WM_GESTURES_WM_GESTURE_HANDLER_H_

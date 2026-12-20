// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_WIDGET_BATTERIES_H_
#define CUTEFISH_SHELL_WIDGETS_WIDGET_BATTERIES_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/dbus.h"
#include "base/signal.h"

namespace cutefish::upower {
class Device;
}

namespace cutefish::shell {

struct BatteryReading {
    enum class Kind {
        Computer,
        Mouse,
        Keyboard,
        Headphones,
        Phone,
        Tablet,
        Pen,
        Other,
    };

    Kind kind = Kind::Other;
    std::string name;
    int percent = 0;
    bool charging = false;

    bool operator==(const BatteryReading &) const = default;
};

// The computer's batteries first, then the devices connected to it.
class BatterySource
{
public:
    virtual ~BatterySource() = default;

    virtual std::vector<BatteryReading> readings() const = 0;
    base::Signal<> changed;
};

// UPower's devices that have a battery.
class UPowerBatteries final : public BatterySource
{
public:
    explicit UPowerBatteries(base::dbus::Connection *systemBus);
    ~UPowerBatteries() override;

    std::vector<BatteryReading> readings() const override;

    // From a device's UPower properties; nullopt for one without a battery.
    static std::optional<BatteryReading> readingOf(const base::dbus::VariantMap &properties);

private:
    void enumerate();
    void setPaths(const std::vector<std::string> &paths);

    base::dbus::Connection *m_bus;
    base::dbus::Proxy m_upower;
    base::dbus::PendingCall m_enumerate;
    std::vector<base::dbus::Match> m_matches;
    std::map<std::string, std::unique_ptr<upower::Device>> m_devices;
    std::vector<base::Subscription> m_subscriptions;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_WIDGET_BATTERIES_H_

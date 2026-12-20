// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/widget_batteries.h"

#include <algorithm>
#include <cmath>

#include "base/i18n.h"
#include "cutefish/upower/device.h"

using cutefish::i18n::tr;

namespace cutefish::shell {

namespace {

// UPower's device types, as its Type property numbers them.
enum UPowerType : int64_t {
    kBattery = 2,
    kMouse = 5,
    kKeyboard = 6,
    kPhone = 8,
    kTablet = 10,
    kPen = 13,
    kHeadset = 17,
    kHeadphones = 19,
};

// UPower's State: charging, or full while plugged in.
constexpr int64_t kCharging = 1;
constexpr int64_t kFullyCharged = 4;

template <typename T>
std::optional<T> property(const base::dbus::VariantMap &properties, const std::string &name)
{
    const auto it = properties.find(name);
    return it != properties.end() ? it->second.get<T>() : std::nullopt;
}

int64_t integer(const base::dbus::VariantMap &properties, const std::string &name)
{
    const auto it = properties.find(name);
    return it != properties.end() ? upower::integerValue(it->second) : 0;
}

} // namespace

UPowerBatteries::UPowerBatteries(base::dbus::Connection *systemBus)
    : m_bus(systemBus)
    , m_upower(systemBus, "org.freedesktop.UPower", "/org/freedesktop/UPower", "org.freedesktop.UPower")
{
    if (!m_bus)
        return;
    m_matches.push_back(m_upower.onSignal("DeviceAdded", [this](const base::dbus::Message &) { enumerate(); }));
    m_matches.push_back(m_upower.onSignal("DeviceRemoved", [this](const base::dbus::Message &) { enumerate(); }));
    enumerate();
}

UPowerBatteries::~UPowerBatteries() = default;

void UPowerBatteries::enumerate()
{
    m_enumerate = m_upower.callAsync("EnumerateDevices", [this](const base::dbus::Reply &reply) {
        std::vector<std::string> paths;
        if (const auto devices = reply.value<std::vector<base::dbus::ObjectPath>>()) {
            for (const base::dbus::ObjectPath &device : *devices)
                paths.push_back(device.path);
        }
        setPaths(paths);
    });
}

void UPowerBatteries::setPaths(const std::vector<std::string> &paths)
{
    m_subscriptions.clear();
    std::map<std::string, std::unique_ptr<upower::Device>> devices;
    for (const std::string &path : paths) {
        auto it = m_devices.find(path);
        devices[path] = it != m_devices.end() ? std::move(it->second) : std::make_unique<upower::Device>(path, m_bus);
    }
    m_devices = std::move(devices);
    for (const auto &[path, device] : m_devices) {
        m_subscriptions.push_back(device->propertiesChanged.connect([this](const base::dbus::VariantMap &) {
            changed();
        }));
    }
    changed();
}

std::optional<BatteryReading> UPowerBatteries::readingOf(const base::dbus::VariantMap &properties)
{
    if (!property<bool>(properties, "IsPresent").value_or(false))
        return std::nullopt;
    const std::optional<double> percentage = property<double>(properties, "Percentage");
    if (!percentage)
        return std::nullopt;
    BatteryReading reading;
    const int64_t type = integer(properties, "Type");
    const bool powerSupply = property<bool>(properties, "PowerSupply").value_or(false);
    switch (type) {
    case kBattery:
        // A battery that does not power the computer belongs to some other device.
        reading.kind = powerSupply ? BatteryReading::Kind::Computer : BatteryReading::Kind::Other;
        break;
    case kMouse:
        reading.kind = BatteryReading::Kind::Mouse;
        break;
    case kKeyboard:
        reading.kind = BatteryReading::Kind::Keyboard;
        break;
    case kPhone:
        reading.kind = BatteryReading::Kind::Phone;
        break;
    case kTablet:
        reading.kind = BatteryReading::Kind::Tablet;
        break;
    case kPen:
        reading.kind = BatteryReading::Kind::Pen;
        break;
    case kHeadset:
    case kHeadphones:
        reading.kind = BatteryReading::Kind::Headphones;
        break;
    default:
        reading.kind = BatteryReading::Kind::Other;
        break;
    }
    reading.name = property<std::string>(properties, "Model").value_or(std::string());
    if (reading.kind == BatteryReading::Kind::Computer || reading.name.empty())
        reading.name = reading.kind == BatteryReading::Kind::Computer ? tr("This Computer") : tr("Device");
    reading.percent = std::clamp(int(std::lround(*percentage)), 0, 100);
    const int64_t state = integer(properties, "State");
    reading.charging = state == kCharging || state == kFullyCharged;
    return reading;
}

std::vector<BatteryReading> UPowerBatteries::readings() const
{
    std::vector<BatteryReading> readings;
    for (const auto &[path, device] : m_devices) {
        if (std::optional<BatteryReading> reading = readingOf(device->properties()))
            readings.push_back(std::move(*reading));
    }
    std::stable_sort(readings.begin(), readings.end(), [](const BatteryReading &a, const BatteryReading &b) {
        return (a.kind == BatteryReading::Kind::Computer) > (b.kind == BatteryReading::Kind::Computer);
    });
    return readings;
}

} // namespace cutefish::shell

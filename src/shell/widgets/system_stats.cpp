// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/widgets/system_stats.h"

#include <sys/statvfs.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>

#include "base/i18n.h"

using cutefish::i18n::format;
using cutefish::i18n::tr;
using cutefish::i18n::trn;

namespace cutefish::shell {

SystemStats::SystemStats(std::string procDirectory, std::string diskPath)
    : m_proc(std::move(procDirectory))
    , m_diskPath(std::move(diskPath))
{
}

void SystemStats::update(std::chrono::steady_clock::time_point now)
{
    const double elapsed = m_lastNetwork ? std::chrono::duration<double>(now - m_lastTime).count() : 0;
    m_lastTime = now;

    if (const std::optional<CpuTimes> cpu = readCpu()) {
        if (m_lastCpu && cpu->total > m_lastCpu->total) {
            m_sample.cpu = std::clamp(double(cpu->busy - std::min(cpu->busy, m_lastCpu->busy))
                                              / double(cpu->total - m_lastCpu->total),
                                      0.0, 1.0);
            m_cpuHistory.push_back(m_sample.cpu);
            if (m_cpuHistory.size() > kHistory)
                m_cpuHistory.pop_front();
        }
        m_lastCpu = cpu;
    }

    if (const std::optional<NetworkBytes> network = readNetwork()) {
        if (m_lastNetwork && elapsed > 0) {
            m_sample.received = double(network->received - std::min(network->received, m_lastNetwork->received))
                    / elapsed;
            m_sample.sent = double(network->sent - std::min(network->sent, m_lastNetwork->sent)) / elapsed;
        }
        m_lastNetwork = network;
    }

    readMemory();
    readDisk();
    readUptime();
}

std::optional<SystemStats::CpuTimes> SystemStats::readCpu() const
{
    std::ifstream file(m_proc + "/stat");
    std::string label;
    if (!(file >> label) || label != "cpu")
        return std::nullopt;
    // user nice system idle iowait irq softirq steal; guest time is already in user.
    uint64_t values[8] = {};
    for (uint64_t &value : values) {
        if (!(file >> value))
            break;
    }
    CpuTimes times;
    for (uint64_t value : values)
        times.total += value;
    times.busy = times.total - values[3] - values[4];
    return times;
}

std::optional<SystemStats::NetworkBytes> SystemStats::readNetwork() const
{
    std::ifstream file(m_proc + "/net/dev");
    if (!file)
        return std::nullopt;
    NetworkBytes bytes;
    std::string line;
    while (std::getline(file, line)) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        std::string name = line.substr(0, colon);
        name.erase(0, name.find_first_not_of(' '));
        if (name == "lo")
            continue;
        std::istringstream fields(line.substr(colon + 1));
        uint64_t values[9] = {};
        for (uint64_t &value : values)
            fields >> value;
        bytes.received += values[0];
        bytes.sent += values[8];
    }
    return bytes;
}

void SystemStats::readMemory()
{
    std::ifstream file(m_proc + "/meminfo");
    uint64_t total = 0;
    uint64_t available = 0;
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream fields(line);
        std::string key;
        uint64_t kibibytes = 0;
        if (!(fields >> key >> kibibytes))
            continue;
        if (key == "MemTotal:")
            total = kibibytes * 1024;
        else if (key == "MemAvailable:")
            available = kibibytes * 1024;
    }
    m_sample.memoryTotal = total;
    m_sample.memoryUsed = total - std::min(total, available);
}

void SystemStats::readDisk()
{
    struct statvfs disk {};
    if (statvfs(m_diskPath.c_str(), &disk) != 0)
        return;
    m_sample.diskTotal = uint64_t(disk.f_blocks) * disk.f_frsize;
    m_sample.diskUsed = uint64_t(disk.f_blocks - disk.f_bfree) * disk.f_frsize;
}

void SystemStats::readUptime()
{
    std::ifstream file(m_proc + "/uptime");
    double seconds = 0;
    if (file >> seconds)
        m_sample.uptimeSeconds = seconds;
}

std::string SystemStats::formatBytes(double bytes)
{
    static const char *const kUnits[] = {"B", "KB", "MB", "GB", "TB"};
    size_t unit = 0;
    while (bytes >= 1000 && unit + 1 < std::size(kUnits)) {
        bytes /= 1000;
        ++unit;
    }
    char number[32];
    std::snprintf(number, sizeof(number), bytes < 10 && unit > 0 ? "%.1f" : "%.0f", bytes);
    return format(tr("{number} {unit}"), {{"number", number}, {"unit", kUnits[unit]}});
}

std::string SystemStats::formatRate(double bytesPerSecond)
{
    return format(tr("{size}/s"), {{"size", formatBytes(bytesPerSecond)}});
}

std::string SystemStats::formatUptime(double seconds)
{
    const uint64_t minutes = uint64_t(seconds / 60);
    const uint64_t hours = minutes / 60;
    const uint64_t days = hours / 24;
    if (days > 0) {
        return format(tr("{days}, {hours}"), {{"days", trn("{n} day", "{n} days", days)},
                                              {"hours", trn("{n} hour", "{n} hours", hours % 24)}});
    }
    if (hours > 0) {
        return format(tr("{hours}, {minutes}"), {{"hours", trn("{n} hour", "{n} hours", hours)},
                                                 {"minutes", trn("{n} minute", "{n} minutes", minutes % 60)}});
    }
    return trn("{n} minute", "{n} minutes", minutes);
}

} // namespace cutefish::shell

// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_WIDGETS_SYSTEM_STATS_H_
#define CUTEFISH_SHELL_WIDGETS_SYSTEM_STATS_H_

#include <chrono>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>

namespace cutefish::shell {

struct SystemSample {
    // 0 to 1; 0 until a second read.
    double cpu = 0;
    uint64_t memoryUsed = 0;
    uint64_t memoryTotal = 0;
    uint64_t diskUsed = 0;
    uint64_t diskTotal = 0;
    // Bytes a second over every interface but loopback; 0 until a second read.
    double received = 0;
    double sent = 0;
    double uptimeSeconds = 0;
};

// The processor, memory, disk and network, read from procfs on each update.
class SystemStats
{
public:
    static constexpr size_t kHistory = 24;

    explicit SystemStats(std::string procDirectory = "/proc", std::string diskPath = "/");

    void update(std::chrono::steady_clock::time_point now);

    const SystemSample &sample() const { return m_sample; }
    // The processor's load at each update, oldest first.
    const std::deque<double> &cpuHistory() const { return m_cpuHistory; }

    // Translated, such as "6.1 GB" and "1.2 MB/s".
    static std::string formatBytes(double bytes);
    static std::string formatRate(double bytesPerSecond);
    // Such as "3 days, 4 hours".
    static std::string formatUptime(double seconds);

private:
    struct CpuTimes {
        uint64_t busy = 0;
        uint64_t total = 0;
    };
    struct NetworkBytes {
        uint64_t received = 0;
        uint64_t sent = 0;
    };

    std::optional<CpuTimes> readCpu() const;
    std::optional<NetworkBytes> readNetwork() const;
    void readMemory();
    void readDisk();
    void readUptime();

    std::string m_proc;
    std::string m_diskPath;
    SystemSample m_sample;
    std::deque<double> m_cpuHistory;
    std::optional<CpuTimes> m_lastCpu;
    std::optional<NetworkBytes> m_lastNetwork;
    std::chrono::steady_clock::time_point m_lastTime;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_WIDGETS_SYSTEM_STATS_H_

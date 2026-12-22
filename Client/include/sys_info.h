#pragma once

#include <string>

// One snapshot of the local machine's health.
struct SystemSnapshot {
    std::string hostname;
    std::string macAddress;
    std::string ipAddress;
    double cpu = 0.0;          // % busy since the previous snapshot
    double ram = 0.0;          // % of memory in use (MemTotal - MemAvailable)
    double hdd = 0.0;          // % of root filesystem in use
    long idleSeconds = 0;      // cumulative CPU idle time since boot
    std::string networkState;  // "connected" / "disconnected"
};

// Collects metrics from /proc and /sys without spawning any processes.
class SystemInfo {
public:
    SystemInfo();
    SystemSnapshot collect();

private:
    struct CpuTimes {
        unsigned long long idle = 0;
        unsigned long long total = 0;
    };
    static bool readCpuTimes(CpuTimes& out);

    CpuTimes previous_{};
    bool havePrevious_ = false;
};

std::string getHostname();
std::string getPrimaryInterface();
std::string getMacAddress(const std::string& iface);
std::string getIPAddress(const std::string& iface);
double getRAMUsage();
double getHDDUtilization();
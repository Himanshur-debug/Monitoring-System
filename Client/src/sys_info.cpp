#include "sys_info.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits.h>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

SystemInfo::SystemInfo() {
    havePrevious_ = readCpuTimes(previous_);
}

bool SystemInfo::readCpuTimes(CpuTimes& out) {
    std::ifstream file("/proc/stat");
    std::string label;
    unsigned long long user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0, steal = 0;
    if (!(file >> label >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal) || label != "cpu") {
        return false;
    }
    out.idle = idle + iowait;
    out.total = user + nice + system + idle + iowait + irq + softirq + steal;
    return true;
}

SystemSnapshot SystemInfo::collect() {
    SystemSnapshot s;
    s.hostname = getHostname();

    const std::string iface = getPrimaryInterface();
    s.networkState = iface.empty() ? "disconnected" : "connected";
    s.macAddress = getMacAddress(iface);
    s.ipAddress = getIPAddress(iface);
    s.ram = getRAMUsage();
    s.hdd = getHDDUtilization();

    // CPU usage is measured over the interval since the last call (the old code
    // reported the average since boot, which barely moves).
    CpuTimes now{};
    if (!havePrevious_) {
        havePrevious_ = readCpuTimes(previous_);
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    if (readCpuTimes(now) && havePrevious_ && now.total > previous_.total) {
        const double dTotal = static_cast<double>(now.total - previous_.total);
        const double dIdle = static_cast<double>(now.idle - previous_.idle);
        s.cpu = std::clamp((1.0 - dIdle / dTotal) * 100.0, 0.0, 100.0);
        const long ticks = sysconf(_SC_CLK_TCK);
        s.idleSeconds = ticks > 0 ? static_cast<long>(now.idle / static_cast<unsigned long long>(ticks)) : 0;
        previous_ = now;
    }
    return s;
}

std::string getHostname() {
    char hostname[HOST_NAME_MAX + 1] = {};
    if (gethostname(hostname, sizeof(hostname) - 1) != 0) return "unknown";
    std::string name(hostname);
    // Keep only printable ASCII; the server rejects anything else.
    name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) { return c < 0x20 || c > 0x7e; }),
               name.end());
    if (name.size() > 64) name.resize(64);
    return name.empty() ? "unknown" : name;
}

// Interface carrying the default route; falls back to the first non-loopback
// interface that is up. Replaces the hard-coded "enp0s3".
std::string getPrimaryInterface() {
    std::ifstream route("/proc/net/route");
    std::string line;
    std::getline(route, line); // header
    while (std::getline(route, line)) {
        std::istringstream iss(line);
        std::string iface, destination;
        if (iss >> iface >> destination && destination == "00000000") return iface;
    }

    std::string fallback;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator("/sys/class/net", ec)) {
        const std::string name = entry.path().filename().string();
        if (name == "lo") continue;
        std::ifstream state(entry.path() / "operstate");
        std::string st;
        state >> st;
        if (st == "up") return name;
        if (fallback.empty()) fallback = name;
    }
    return fallback;
}

// Reads the MAC from sysfs instead of parsing `ifconfig` output via popen()
// (which depended on PATH and on a tool that is often not installed).
std::string getMacAddress(const std::string& iface) {
    if (!iface.empty() && iface.find('/') == std::string::npos) {
        std::ifstream f("/sys/class/net/" + iface + "/address");
        std::string mac;
        if (f >> mac && mac.size() == 17 && mac != "00:00:00:00:00:00") return mac;
    }
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator("/sys/class/net", ec)) {
        if (entry.path().filename() == "lo") continue;
        std::ifstream f(entry.path() / "address");
        std::string mac;
        if (f >> mac && mac.size() == 17 && mac != "00:00:00:00:00:00") return mac;
    }
    return "00:00:00:00:00:00";
}

std::string getIPAddress(const std::string& iface) {
    ifaddrs* ifaddr = nullptr;
    if (getifaddrs(&ifaddr) == -1) return "0.0.0.0";

    std::string preferred;
    std::string fallback;
    for (ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
        if (ifa->ifa_flags & IFF_LOOPBACK) continue;
        char ip[INET_ADDRSTRLEN] = {};
        auto* addr = reinterpret_cast<sockaddr_in*>(ifa->ifa_addr);
        if (!inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip))) continue;
        if (iface == ifa->ifa_name) {
            preferred = ip;
            break;
        }
        if (fallback.empty()) fallback = ip;
    }
    freeifaddrs(ifaddr);
    if (!preferred.empty()) return preferred;
    return fallback.empty() ? "127.0.0.1" : fallback;
}

double getRAMUsage() {
    std::ifstream file("/proc/meminfo");
    std::string key;
    unsigned long long value = 0;
    std::string unit;
    unsigned long long total = 0, available = 0, freeMem = 0;
    bool haveAvailable = false;
    while (file >> key >> value) {
        std::getline(file, unit);
        if (key == "MemTotal:") total = value;
        else if (key == "MemAvailable:") { available = value; haveAvailable = true; }
        else if (key == "MemFree:") freeMem = value;
    }
    if (total == 0) return 0.0;
    // MemAvailable accounts for reclaimable cache; MemFree alone overstates usage.
    const unsigned long long avail = haveAvailable ? available : freeMem;
    return std::clamp(100.0 * static_cast<double>(total - std::min(avail, total)) / static_cast<double>(total),
                      0.0, 100.0);
}

double getHDDUtilization() {
    struct statvfs st{};
    if (statvfs("/", &st) != 0) return 0.0;
    const double used = static_cast<double>(st.f_blocks - st.f_bfree) * st.f_frsize;
    const double avail = static_cast<double>(st.f_bavail) * st.f_frsize;
    if (used + avail <= 0.0) return 0.0;
    // Same formula as `df`: reserved blocks are not counted as available.
    return std::clamp(100.0 * used / (used + avail), 0.0, 100.0);
}

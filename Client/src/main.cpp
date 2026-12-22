#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "client.h"

namespace fs = std::filesystem;

namespace {

extern "C" void onSignal(int) { Client::requestStop(); }

std::string resolvePath(const fs::path& base, const std::string& p) {
    if (p.empty()) return p;
    fs::path path(p);
    return path.is_absolute() ? path.string() : (base / path).lexically_normal().string();
}

std::string asString(const json& v) {
    return v.is_string() ? v.get<std::string>() : v.dump();
}

ClientOptions loadConfig(const fs::path& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("failed to open configuration file: " + file.string());
    const json j = json::parse(in);
    const fs::path base = fs::absolute(file).parent_path();

    ClientOptions o;
    std::string ca;
    if (j.is_array()) {
        // Legacy layout: [ {serverIP, serverPort, authKey}, {serverCrt} ]
        o.host = j.at(0).at("serverIP").get<std::string>();
        o.port = asString(j.at(0).at("serverPort"));
        o.authKey = j.at(0).value("authKey", "");
        ca = j.at(1).at("serverCrt").get<std::string>();
    } else {
        const auto& s = j.at("server");
        o.host = s.at("host").get<std::string>();
        o.port = asString(s.at("port"));
        o.authKey = s.value("authKey", "");
        o.tlsServerName = s.value("tlsServerName", "");
        ca = j.at("tls").at("caCertificate").get<std::string>();
        o.interval = std::chrono::seconds(std::max(1, j.value("intervalSeconds", 5)));
        o.maxReconnectAttempts = std::max(0, j.value("maxReconnectAttempts", 0));
        o.logFile = j.value("logFile", o.logFile);
    }
    if (const char* key = std::getenv("MONITOR_AUTH_KEY"); key && *key) o.authKey = key;
    if (o.authKey.empty()) throw std::runtime_error("authKey is empty: set server.authKey or MONITOR_AUTH_KEY");
    o.caFile = resolvePath(base, ca);
    if (!o.logFile.empty()) o.logFile = resolvePath(base, o.logFile);
    return o;
}

} // namespace

int main(int argc, char* argv[]) {
    struct sigaction sa{};
    sa.sa_handler = onSignal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    std::signal(SIGPIPE, SIG_IGN);

    try {
        std::string configPath;
        if (argc > 1) {
            configPath = argv[1];
        } else {
            // The Qt launcher passes the path on stdin.
            std::getline(std::cin, configPath);
        }
        if (configPath.empty()) throw std::runtime_error("usage: Client <config.json>");

        Client client(loadConfig(configPath));
        return client.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal: " << e.what() << std::endl;
        return 1;
    }
}
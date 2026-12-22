#include <boost/asio.hpp>
#include <nlohmann/json.hpp>
#include <sys/stat.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "DatabaseInitializer.h"
#include "server.h"

namespace fs = std::filesystem;

namespace {

struct AppConfig {
    DbSettings db;
    ServerOptions server;
};

std::string envOr(const char* name, const std::string& fallback) {
    const char* v = std::getenv(name);
    return (v && *v) ? std::string(v) : fallback;
}

// Relative certificate paths are resolved against the config file's folder so
// the server works regardless of the current working directory.
std::string resolvePath(const fs::path& base, const std::string& p) {
    if (p.empty()) return p;
    fs::path path(p);
    return path.is_absolute() ? path.string() : (base / path).lexically_normal().string();
}

void warnIfWorldReadable(const fs::path& file) {
    struct stat st{};
    if (::stat(file.c_str(), &st) == 0 && (st.st_mode & (S_IRWXG | S_IRWXO))) {
        std::cerr << "WARNING: " << file << " is accessible by other users; run: chmod 600 " << file
                  << std::endl;
    }
}

AppConfig loadConfig(const fs::path& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("failed to open configuration file: " + file.string());
    const json j = json::parse(in);
    const fs::path base = fs::absolute(file).parent_path();

    AppConfig cfg;
    std::string cert;
    std::string key;

    if (j.is_array()) {
        // Legacy layout: [ {db...}, {authKey, port}, {serverCrt, serverKey} ]
        const auto& d = j.at(0);
        std::string addr = d.at("dbAddress").get<std::string>();
        auto colon = addr.rfind(':');
        cfg.db.host = addr.substr(0, colon);
        if (colon != std::string::npos) cfg.db.port = static_cast<unsigned short>(std::stoi(addr.substr(colon + 1)));
        cfg.db.user = d.at("dbUser").get<std::string>();
        cfg.db.password = d.value("dbPassword", "");
        cfg.db.schema = d.value("dbName", cfg.db.schema);
        cfg.server.authKey = j.at(1).value("authKey", "");
        cfg.server.port = j.at(1).at("port").get<unsigned short>();
        cert = j.at(2).at("serverCrt").get<std::string>();
        key = j.at(2).at("serverKey").get<std::string>();
    } else {
        const auto& d = j.at("database");
        cfg.db.host = d.value("host", cfg.db.host);
        cfg.db.port = d.value("port", cfg.db.port);
        cfg.db.user = d.at("user").get<std::string>();
        cfg.db.password = d.value("password", "");
        cfg.db.schema = d.value("name", cfg.db.schema);

        const auto& s = j.at("server");
        cfg.server.bindAddress = s.value("bindAddress", cfg.server.bindAddress);
        cfg.server.port = s.value("port", cfg.server.port);
        cfg.server.authKey = s.value("authKey", "");
        cfg.server.alertThreshold = s.value("alertThreshold", cfg.server.alertThreshold);
        cfg.server.maxClients = s.value("maxClients", cfg.server.maxClients);

        const auto& t = j.at("tls");
        cert = t.at("certificate").get<std::string>();
        key = t.at("privateKey").get<std::string>();
        cfg.server.keyPassword = t.value("privateKeyPassword", "");
    }

    // Secrets may be supplied via environment instead of being stored on disk.
    cfg.db.password = envOr("MONITOR_DB_PASSWORD", cfg.db.password);
    cfg.server.authKey = envOr("MONITOR_AUTH_KEY", cfg.server.authKey);
    cfg.server.keyPassword = envOr("MONITOR_TLS_KEY_PASSWORD", cfg.server.keyPassword);

    cfg.server.certFile = resolvePath(base, cert);
    cfg.server.keyFile = resolvePath(base, key);

    if (cfg.server.authKey.empty()) {
        throw std::runtime_error("authKey is empty: set server.authKey or MONITOR_AUTH_KEY");
    }
    if (cfg.server.authKey.size() < 16) {
        std::cerr << "WARNING: authKey is shorter than 16 characters; use a long random value "
                     "(e.g. `openssl rand -hex 32`)." << std::endl;
    }
    if (cfg.db.user == "root") {
        std::cerr << "WARNING: connecting to MySQL as root; create a least-privilege user instead." << std::endl;
    }
    return cfg;
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        std::string configPath;
        if (argc > 1) {
            configPath = argv[1];
        } else {
            // The Qt launcher passes the path on stdin.
            std::getline(std::cin, configPath);
        }
        if (configPath.empty()) throw std::runtime_error("usage: Server <config.json>");

        warnIfWorldReadable(configPath);
        AppConfig cfg = loadConfig(configPath);

        net::io_context ioc{1};

        DatabaseInitializer db(cfg.db);
        db.initializeDatabase();

        Server server(ioc, cfg.server, db);
        server.run();

        // Async-signal-safe shutdown (the old handler used iostreams/exit()).
        net::signal_set signals(ioc, SIGINT, SIGTERM);
        signals.async_wait([&ioc](const beast::error_code&, int) {
            std::cout << "\nServer shutting down." << std::endl;
            ioc.stop();
        });

        ioc.run();
    } catch (const std::exception& e) {
        std::cerr << "Fatal: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
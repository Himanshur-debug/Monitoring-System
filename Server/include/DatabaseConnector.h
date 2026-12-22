#pragma once

#include <cppconn/connection.h>

#include <memory>
#include <string>

struct DbSettings {
    std::string host = "127.0.0.1";
    unsigned short port = 3306;
    std::string user;
    std::string password;
    std::string schema = "Sysmonitor";
};

// Owns the MySQL connection and knows how to (re)establish it.
class DatabaseConnector {
public:
    explicit DatabaseConnector(DbSettings settings);
    ~DatabaseConnector();

    DatabaseConnector(const DatabaseConnector&) = delete;
    DatabaseConnector& operator=(const DatabaseConnector&) = delete;

    // Opens a fresh connection; throws sql::SQLException on failure.
    void connect();
    bool isConnected() const;
    void disconnect();

    sql::Connection& connection();
    const DbSettings& settings() const { return settings_; }

private:
    DbSettings settings_;
    std::unique_ptr<sql::Connection> connection_;
};

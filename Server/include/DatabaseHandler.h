#pragma once

#include <cppconn/connection.h>
#include <cppconn/prepared_statement.h>

#include <memory>
#include <string>

struct SystemSample {
    std::string hostname;
    std::string macAddress;
    std::string ipAddress;
    double cpu = 0.0;
    double ram = 0.0;
    double hdd = 0.0;
    std::string idleTime;
    std::string networkState;
};

// Executes the (pre-compiled) statements used on the hot path.
class DatabaseHandler {
public:
    explicit DatabaseHandler(sql::Connection& connection);

    void upsertClient(const std::string& macAddr, const std::string& hostname);
    void insertSample(const SystemSample& sample);

private:
    // Prepared once per connection and reused for every sample instead of
    // being re-parsed by MySQL on each message.
    std::unique_ptr<sql::PreparedStatement> upsertClient_;
    std::unique_ptr<sql::PreparedStatement> insertSample_;
};

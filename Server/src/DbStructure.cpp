#include "DbStructure.h"

#include <cppconn/statement.h>

#include <cctype>
#include <memory>
#include <stdexcept>

bool DbStructure::isSafeIdentifier(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    for (unsigned char c : name) {
        if (!(std::isalnum(c) || c == '_')) return false;
    }
    return true;
}

void DbStructure::ensure(sql::Connection& connection, const std::string& schema) {
    // The schema name cannot be bound as a parameter, so it is strictly validated
    // before being interpolated into DDL to rule out SQL injection via config.
    if (!isSafeIdentifier(schema)) {
        throw std::invalid_argument("invalid database name in configuration: only [A-Za-z0-9_] allowed");
    }

    std::unique_ptr<sql::Statement> stmt(connection.createStatement());
    stmt->execute("CREATE DATABASE IF NOT EXISTS `" + schema + "`");
    connection.setSchema(schema);

    stmt->execute(
        "CREATE TABLE IF NOT EXISTS client_details ("
        "mac_address VARCHAR(17) NOT NULL PRIMARY KEY, "
        "System_Name VARCHAR(64) NOT NULL)");

    stmt->execute(
        "CREATE TABLE IF NOT EXISTS system_Info ("
        "id BIGINT AUTO_INCREMENT PRIMARY KEY, "
        "mac_address VARCHAR(17) NOT NULL, "
        "ip_address VARCHAR(45), "
        "timestamp TIMESTAMP DEFAULT CURRENT_TIMESTAMP, "
        "RAM_Usage DOUBLE(10,2), "
        "CPU_Utilization DOUBLE(10,2), "
        "Idle_Time VARCHAR(50), "
        "HDD_Utilization DOUBLE(10,2), "
        "Network_Stats VARCHAR(32), "
        "KEY idx_mac_time (mac_address, timestamp), "
        "FOREIGN KEY (mac_address) REFERENCES client_details(mac_address))");
}

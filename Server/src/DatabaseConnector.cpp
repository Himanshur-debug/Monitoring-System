#include "DatabaseConnector.h"

#include <cppconn/driver.h>
#include <cppconn/exception.h>
#include <mysql_driver.h>

#include <stdexcept>
#include <utility>

DatabaseConnector::DatabaseConnector(DbSettings settings) : settings_(std::move(settings)) {}

DatabaseConnector::~DatabaseConnector() { disconnect(); }

void DatabaseConnector::connect() {
    disconnect();

    sql::ConnectOptionsMap options;
    options["hostName"] = sql::SQLString(settings_.host);
    options["port"] = static_cast<int>(settings_.port);
    options["userName"] = sql::SQLString(settings_.user);
    options["password"] = sql::SQLString(settings_.password);
    options["OPT_CONNECT_TIMEOUT"] = 5;
    options["OPT_READ_TIMEOUT"] = 10;
    options["OPT_WRITE_TIMEOUT"] = 10;
    options["OPT_CHARSET_NAME"] = sql::SQLString("utf8mb4");

    sql::mysql::MySQL_Driver* driver = sql::mysql::get_mysql_driver_instance();
    connection_.reset(driver->connect(options));
}

bool DatabaseConnector::isConnected() const {
    return connection_ && !connection_->isClosed() && connection_->isValid();
}

void DatabaseConnector::disconnect() {
    if (connection_) {
        try {
            connection_->close();
        } catch (const sql::SQLException&) {
            // already gone - nothing to do
        }
        connection_.reset();
    }
}

sql::Connection& DatabaseConnector::connection() {
    if (!connection_) {
        throw std::runtime_error("database connection is not open");
    }
    return *connection_;
}

#include "DatabaseInitializer.h"

#include <cppconn/exception.h>

#include <iostream>
#include <utility>

DatabaseInitializer::DatabaseInitializer(DbSettings settings) : connector_(std::move(settings)) {}

void DatabaseInitializer::open() {
    handler_.reset();
    connector_.connect();
    DbStructure::ensure(connector_.connection(), connector_.settings().schema);
    handler_ = std::make_unique<DatabaseHandler>(connector_.connection());
}

void DatabaseInitializer::initializeDatabase() {
    open();
    std::cout << "Database connected." << std::endl;
}

bool DatabaseInitializer::insertSystemInformation(const SystemSample& sample) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        try {
            if (!handler_ || !connector_.isConnected()) {
                open();
            }
            handler_->upsertClient(sample.macAddress, sample.hostname);
            handler_->insertSample(sample);
            return true;
        } catch (const sql::SQLException& e) {
            std::cerr << "Database error (code " << e.getErrorCode() << "): " << e.what() << std::endl;
            handler_.reset(); // force reconnect + re-prepare on the next attempt
        } catch (const std::exception& e) {
            std::cerr << "Database error: " << e.what() << std::endl;
            handler_.reset();
        }
    }
    return false;
}

#pragma once

#include "DatabaseConnector.h"
#include "DatabaseHandler.h"
#include "DbStructure.h"

#include <memory>

// Facade used by the network layer: owns the connection, schema setup and
// statement cache, and transparently reconnects if MySQL drops the link.
class DatabaseInitializer {
public:
    explicit DatabaseInitializer(DbSettings settings);

    DatabaseInitializer(const DatabaseInitializer&) = delete;
    DatabaseInitializer& operator=(const DatabaseInitializer&) = delete;

    // Connects and creates the schema; throws on failure.
    void initializeDatabase();

    // Returns false if the sample could not be stored (after one reconnect attempt).
    bool insertSystemInformation(const SystemSample& sample);

private:
    void open();

    DatabaseConnector connector_;
    std::unique_ptr<DatabaseHandler> handler_;
};

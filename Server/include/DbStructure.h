#pragma once

#include <cppconn/connection.h>

#include <string>

// Creates the schema and tables used by the monitoring server.
class DbStructure {
public:
    // Throws std::invalid_argument if `schema` is not a safe SQL identifier.
    static void ensure(sql::Connection& connection, const std::string& schema);

    static bool isSafeIdentifier(const std::string& name);
};

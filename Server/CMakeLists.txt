add_executable(Server
    src/main.cpp
    src/server.cpp
    src/DatabaseConnector.cpp
    src/DatabaseHandler.cpp
    src/DatabaseInitializer.cpp
    src/DbStructure.cpp
)

target_include_directories(Server PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(Server PRIVATE
    monitor_hardening
    Boost::boost
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
    nlohmann_json::nlohmann_json
    mysqlcppconn
)
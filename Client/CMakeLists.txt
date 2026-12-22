add_executable(Client
    src/main.cpp
    src/client.cpp
    src/sys_info.cpp
)

target_include_directories(Client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(Client PRIVATE
    monitor_hardening
    Boost::boost
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
    nlohmann_json::nlohmann_json
)
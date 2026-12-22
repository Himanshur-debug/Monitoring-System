#pragma once

#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <string>

#include "sys_info.h"

namespace net = boost::asio;
namespace beast = boost::beast;
namespace websocket = beast::websocket;
namespace ssl = boost::asio::ssl;
using tcp = boost::asio::ip::tcp;
using json = nlohmann::json;

struct ClientOptions {
    std::string host = "127.0.0.1";
    std::string port = "8080";
    std::string authKey;
    std::string caFile;          // certificate (or CA) used to verify the server
    std::string tlsServerName;   // name expected in the server certificate (defaults to host)
    std::chrono::seconds interval{5};
    std::chrono::seconds ioTimeout{15};
    std::chrono::seconds maxBackoff{60};
    int maxReconnectAttempts = 0; // 0 = keep retrying forever
    std::string logFile = "client_log.txt";
};

class Client {
public:
    explicit Client(ClientOptions options);

    // Blocks until stop() is requested, authentication fails, or the retry
    // budget is exhausted. Returns a process exit code.
    int run();

    // Async-signal-safe.
    static void requestStop() noexcept { stopRequested_ = true; }

private:
    using WsStream = websocket::stream<beast::ssl_stream<beast::tcp_stream>>;

    enum class SessionResult { Stopped, AuthFailed, ConnectionLost };

    SessionResult session();
    void connect();
    bool authenticate();
    bool exchange(const std::string& payload);
    void disconnect();
    std::string readMessage();
    void writeMessage(const std::string& message);
    bool sleepInterruptible(std::chrono::seconds duration) const;
    void log(const std::string& level, const std::string& message);

    template <class Initiate>
    beast::error_code await(Initiate&& initiate);

    ClientOptions options_;
    net::io_context ioc_;
    std::unique_ptr<ssl::context> ctx_;
    std::unique_ptr<WsStream> ws_;
    beast::flat_buffer buffer_;
    SystemInfo sysInfo_;

    static std::atomic<bool> stopRequested_;
};
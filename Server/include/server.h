#pragma once

#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <deque>
#include <memory>
#include <string>

#include "DatabaseInitializer.h"

namespace net = boost::asio;
namespace beast = boost::beast;
namespace websocket = beast::websocket;
namespace ssl = boost::asio::ssl;
using tcp = boost::asio::ip::tcp;
using json = nlohmann::json;

// Runtime settings for the monitoring server (populated from config.json).
struct ServerOptions {
    std::string authKey;
    unsigned short port = 8080;
    std::string bindAddress = "0.0.0.0";
    std::string certFile;
    std::string keyFile;
    std::string keyPassword;                 // only needed for encrypted private keys
    double alertThreshold = 70.0;            // % for CPU / RAM / HDD warnings
    std::size_t maxClients = 256;            // concurrent session cap (DoS protection)
    std::size_t maxMessageBytes = 16 * 1024; // websocket frame/message limit
    std::chrono::seconds authTimeout{10};    // time allowed to present the key
    std::chrono::seconds idleTimeout{30};    // drop silent peers
};

class Server {
public:
    Server(net::io_context& ioc, ServerOptions options, DatabaseInitializer& db);
    void run();

private:
    void doAccept();

    net::io_context& ioc_;
    ServerOptions options_;
    DatabaseInitializer& db_;
    ssl::context ctx_;
    tcp::acceptor acceptor_;
    std::shared_ptr<std::size_t> activeSessions_;
};

class ClientSession : public std::enable_shared_from_this<ClientSession> {
public:
    ClientSession(tcp::socket&& socket, ssl::context& ctx, const ServerOptions& options,
                  DatabaseInitializer& db, std::shared_ptr<std::size_t> activeSessions);
    ~ClientSession();

    ClientSession(const ClientSession&) = delete;
    ClientSession& operator=(const ClientSession&) = delete;

    void start();

private:
    using WsStream = websocket::stream<beast::ssl_stream<beast::tcp_stream>>;

    void onTlsHandshake(beast::error_code ec);
    void onWsAccept(beast::error_code ec);
    void onAuthTimeout(beast::error_code ec);
    void doRead();
    void onRead(beast::error_code ec, std::size_t bytes);
    void handleAuth(const std::string& message);
    void handleMetrics(const std::string& message);
    void send(json reply, bool closeAfter = false);
    void doWrite();
    void onWrite(beast::error_code ec, std::size_t bytes);
    void closeGracefully();
    void logError(const beast::error_code& ec, const char* what) const;

    WsStream ws_;
    net::steady_timer authTimer_;
    beast::flat_buffer buffer_;
    std::deque<std::string> writeQueue_; // owned buffers keep async_write data alive
    const ServerOptions& options_;
    DatabaseInitializer& db_;
    std::shared_ptr<std::size_t> activeSessions_;
    std::string peer_;
    std::string boundMac_;   // a session may only report for one machine
    bool authenticated_ = false;
    bool closing_ = false;
    bool closeAfterFlush_ = false;
    int invalidMessages_ = 0;
};

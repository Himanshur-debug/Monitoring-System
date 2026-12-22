#include "client.h"

#include <openssl/ssl.h>

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <thread>

namespace {

constexpr std::size_t kMaxMessageBytes = 64 * 1024;
constexpr std::uintmax_t kMaxLogBytes = 1024 * 1024; // rotate client log at 1 MiB

std::string timestamp() {
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    std::ostringstream os;
    os << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
    return os.str();
}

std::string fixed2(double v) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(2) << v;
    return os.str();
}

bool isIpAddress(const std::string& host) {
    beast::error_code ec;
    net::ip::make_address(host, ec);
    return !ec;
}

std::string statusOf(const json& j) {
    auto it = j.find("status");
    if (it == j.end()) return {};
    if (it->is_string()) return it->get<std::string>();
    if (it->is_number_integer()) return std::to_string(it->get<int>());
    return {};
}

} // namespace

std::atomic<bool> Client::stopRequested_{false};

Client::Client(ClientOptions options) : options_(std::move(options)) {
    if (options_.tlsServerName.empty()) options_.tlsServerName = options_.host;
}

// Runs a single async operation to completion on the private io_context.
// Using async ops (instead of blocking calls) lets beast::tcp_stream enforce
// timeouts, so a stalled server can no longer hang the client forever.
template <class Initiate>
beast::error_code Client::await(Initiate&& initiate) {
    bool done = false;
    beast::error_code result;
    initiate([&done, &result](beast::error_code ec, auto&&...) {
        result = ec;
        done = true;
    });
    if (ioc_.stopped()) ioc_.restart();
    while (!done && ioc_.run_one() > 0) {
    }
    if (!done) result = net::error::operation_aborted;
    return result;
}

void Client::connect() {
    // A fresh context/stream per attempt: the previous implementation replaced
    // ctx_ *after* the stream had been built from it, so the CA file and
    // verify_peer were never applied (any certificate was accepted), and a
    // failed stream could not be reused for reconnects.
    ws_.reset();
    ctx_ = std::make_unique<ssl::context>(ssl::context::tls_client);
    SSL_CTX_set_min_proto_version(ctx_->native_handle(), TLS1_2_VERSION);
    ctx_->set_verify_mode(ssl::verify_peer | ssl::verify_fail_if_no_peer_cert);
    ctx_->load_verify_file(options_.caFile);
    ctx_->set_verify_callback(ssl::host_name_verification(options_.tlsServerName));

    ws_ = std::make_unique<WsStream>(ioc_, *ctx_);
    buffer_.clear();

    if (!isIpAddress(options_.tlsServerName) &&
        !SSL_set_tlsext_host_name(ws_->next_layer().native_handle(), options_.tlsServerName.c_str())) {
        throw beast::system_error(beast::error_code(static_cast<int>(::ERR_get_error()),
                                                    net::error::get_ssl_category()));
    }

    tcp::resolver resolver(ioc_);
    auto results = resolver.resolve(options_.host, options_.port);

    auto& tcpLayer = beast::get_lowest_layer(*ws_);
    tcpLayer.expires_after(options_.ioTimeout);
    if (auto ec = await([&](auto h) { tcpLayer.async_connect(results, std::move(h)); })) {
        throw beast::system_error(ec, "connect");
    }

    tcpLayer.expires_after(options_.ioTimeout);
    if (auto ec = await([&](auto h) { ws_->next_layer().async_handshake(ssl::stream_base::client, std::move(h)); })) {
        throw beast::system_error(ec, "TLS handshake");
    }
    std::cout << "SSL Handshake: Success" << std::endl;

    ws_->read_message_max(kMaxMessageBytes);
    ws_->set_option(websocket::stream_base::decorator(
        [](websocket::request_type& req) { req.set(beast::http::field::user_agent, "MonitoringClient"); }));
    const std::string hostHeader = options_.host + ":" + options_.port;
    tcpLayer.expires_after(options_.ioTimeout);
    if (auto ec = await([&](auto h) { ws_->async_handshake(hostHeader, "/", std::move(h)); })) {
        throw beast::system_error(ec, "WebSocket handshake");
    }
    std::cout << "WebSocket Handshake: Success" << std::endl;
}

std::string Client::readMessage() {
    buffer_.clear();
    beast::get_lowest_layer(*ws_).expires_after(options_.ioTimeout);
    if (auto ec = await([&](auto h) { ws_->async_read(buffer_, std::move(h)); })) {
        throw beast::system_error(ec, "read");
    }
    return beast::buffers_to_string(buffer_.data());
}

void Client::writeMessage(const std::string& message) {
    ws_->text(true);
    beast::get_lowest_layer(*ws_).expires_after(options_.ioTimeout);
    if (auto ec = await([&](auto h) { ws_->async_write(net::buffer(message), std::move(h)); })) {
        throw beast::system_error(ec, "write");
    }
}

bool Client::authenticate() {
    writeMessage(options_.authKey);
    const json reply = json::parse(readMessage(), nullptr, false);
    if (reply.is_discarded() || statusOf(reply) != "1") {
        std::cout << "Verifying Connection key: Failed" << std::endl;
        log("ERROR", "authentication rejected by server");
        return false;
    }
    std::cout << "Verifying Connection key: Success" << std::endl;
    log("INFO", "connected and authenticated to " + options_.host + ":" + options_.port);
    return true;
}

bool Client::exchange(const std::string& payload) {
    // One retry if the server reports it could not store the sample.
    for (int attempt = 0; attempt < 2; ++attempt) {
        writeMessage(payload);
        const json reply = json::parse(readMessage(), nullptr, false);
        if (reply.is_discarded()) {
            log("WARN", "malformed reply from server");
            return false;
        }
        const std::string status = statusOf(reply);
        const std::string message = reply.value("message", std::string{});
        if (status == "1") {
            std::cout << message << std::endl;
            log("INFO", "sample delivered");
            return true;
        }
        if (status == "-1" && attempt == 0) {
            std::cout << "Data is not reachable to server... retrying" << std::endl;
            log("WARN", "server could not store sample, retrying");
            continue;
        }
        std::cout << "Server rejected sample: " << message << std::endl;
        log("WARN", "server rejected sample: " + message);
        return false;
    }
    return false;
}

void Client::disconnect() {
    if (!ws_) return;
    if (ws_->is_open()) {
        try {
            writeMessage(json{{"status", "0"}}.dump());
            beast::get_lowest_layer(*ws_).expires_after(std::chrono::seconds(3));
            await([&](auto h) { ws_->async_close(websocket::close_code::normal, std::move(h)); });
        } catch (const std::exception&) {
            // best effort
        }
    }
    beast::error_code ignored;
    beast::get_lowest_layer(*ws_).socket().close(ignored);
    ioc_.restart();
    ioc_.poll(); // flush any cancelled handlers before the stream is destroyed
    ws_.reset();
}

Client::SessionResult Client::session() {
    try {
        std::cout << "Connecting to " << options_.host << ":" << options_.port << " ..." << std::endl;
        connect();
        if (!authenticate()) {
            disconnect();
            return SessionResult::AuthFailed;
        }
        std::cout << "@status connected" << std::endl;

        while (!stopRequested_) {
            const SystemSnapshot s = sysInfo_.collect();
            json msg = {
                {"status", "1"},
                {"hostname", s.hostname},
                {"macAddress", s.macAddress},
                {"ipAddress", s.ipAddress},
                {"cpu", fixed2(s.cpu)},
                {"ram", fixed2(s.ram)},
                {"hddUtilization", fixed2(s.hdd)},
                {"netstate", s.networkState},
                {"idleTime", std::to_string(s.idleSeconds)},
            };
            // Machine-readable line consumed by the Qt dashboard.
            std::cout << "@metrics " << msg.dump() << std::endl;
            exchange(msg.dump());
            if (!sleepInterruptible(options_.interval)) break;
        }
        disconnect();
        return SessionResult::Stopped;
    } catch (const std::exception& e) {
        std::cout << "Connection error: " << e.what() << std::endl;
        log("ERROR", e.what());
        beast::error_code ignored;
        if (ws_) beast::get_lowest_layer(*ws_).socket().close(ignored);
        ioc_.restart();
        ioc_.poll();
        ws_.reset();
        return SessionResult::ConnectionLost;
    }
}

int Client::run() {
    int attempts = 0;
    auto backoff = std::chrono::seconds(2);

    while (!stopRequested_) {
        const auto started = std::chrono::steady_clock::now();
        const SessionResult result = session();
        if (result == SessionResult::Stopped) break;
        if (result == SessionResult::AuthFailed) {
            std::cout << "@status auth_failed" << std::endl;
            return 2;
        }

        std::cout << "@status disconnected" << std::endl;
        // A session that stayed up for a while resets the retry budget.
        if (std::chrono::steady_clock::now() - started > options_.interval * 3) {
            attempts = 0;
            backoff = std::chrono::seconds(2);
        }
        if (options_.maxReconnectAttempts > 0 && ++attempts > options_.maxReconnectAttempts) {
            std::cout << "Not able to connect" << std::endl;
            log("ERROR", "giving up after " + std::to_string(options_.maxReconnectAttempts) + " attempts");
            return 1;
        }
        std::cout << "Server not responding. Retrying in " << backoff.count() << "s..." << std::endl;
        if (!sleepInterruptible(backoff)) break;
        backoff = std::min(backoff * 2, options_.maxBackoff);
    }
    std::cout << "@status stopped" << std::endl;
    std::cout << "Client stopped." << std::endl;
    return 0;
}

bool Client::sleepInterruptible(std::chrono::seconds duration) const {
    const auto deadline = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < deadline) {
        if (stopRequested_) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return !stopRequested_;
}

void Client::log(const std::string& level, const std::string& message) {
    if (options_.logFile.empty()) return;
    std::error_code ec;
    if (std::filesystem::exists(options_.logFile, ec) &&
        std::filesystem::file_size(options_.logFile, ec) > kMaxLogBytes) {
        std::filesystem::rename(options_.logFile, options_.logFile + ".1", ec);
    }
    std::ofstream file(options_.logFile, std::ios_base::app);
    if (file) file << timestamp() << " [" << level << "] " << message << '\n';
}

#include "server.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/ssl.h>

#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <utility>

namespace {

constexpr int kMaxInvalidMessages = 5;
constexpr std::size_t kMaxHostname = 64;
constexpr std::size_t kMaxIdleTime = 50;
constexpr std::size_t kMaxNetState = 32;

std::ostream& log() {
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    return std::cout << '[' << std::put_time(&tm, "%H:%M:%S") << "] ";
}

// Constant-time key comparison. Both inputs are hashed first so neither the
// content nor the length of the configured key leaks through timing.
bool keysEqual(const std::string& a, const std::string& b) {
    unsigned char da[EVP_MAX_MD_SIZE];
    unsigned char db[EVP_MAX_MD_SIZE];
    unsigned int la = 0;
    unsigned int lb = 0;
    if (EVP_Digest(a.data(), a.size(), da, &la, EVP_sha256(), nullptr) != 1 ||
        EVP_Digest(b.data(), b.size(), db, &lb, EVP_sha256(), nullptr) != 1 || la != lb) {
        return false;
    }
    return CRYPTO_memcmp(da, db, la) == 0;
}

bool isPrintable(const std::string& s) {
    for (unsigned char c : s) {
        if (c < 0x20 || c > 0x7e) return false;
    }
    return true;
}

bool readString(const json& j, const char* key, std::size_t maxLen, std::string& out) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return false;
    const auto& s = it->get_ref<const std::string&>();
    if (s.empty() || s.size() > maxLen || !isPrintable(s)) return false;
    out = s;
    return true;
}

// Accepts a JSON number or a numeric string (optionally suffixed with '%', as
// sent by older clients) in the range [0, 100].
bool readPercent(const json& j, const char* key, double& out) {
    auto it = j.find(key);
    if (it == j.end()) return false;
    double value = 0.0;
    if (it->is_number()) {
        value = it->get<double>();
    } else if (it->is_string()) {
        const auto& s = it->get_ref<const std::string&>();
        if (s.empty() || s.size() > 32) return false;
        char* end = nullptr;
        errno = 0;
        value = std::strtod(s.c_str(), &end);
        if (end == s.c_str() || errno != 0) return false;
        if (*end == '%') ++end;
        if (*end != '\0') return false;
    } else {
        return false;
    }
    if (!std::isfinite(value) || value < 0.0 || value > 100.0) return false;
    out = value;
    return true;
}

bool readIdle(const json& j, std::string& out) {
    auto it = j.find("idleTime");
    if (it == j.end()) return false;
    if (it->is_number()) {
        double v = it->get<double>();
        if (!std::isfinite(v) || v < 0) return false;
        std::ostringstream os;
        os << std::fixed << std::setprecision(0) << v;
        out = os.str();
        return true;
    }
    return readString(j, "idleTime", kMaxIdleTime, out);
}

bool normalizeMac(std::string& mac) {
    if (mac.size() != 17) return false;
    for (std::size_t i = 0; i < mac.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(mac[i]);
        if (i % 3 == 2) {
            if (c != ':' && c != '-') return false;
            mac[i] = ':';
        } else {
            if (!std::isxdigit(c)) return false;
            mac[i] = static_cast<char>(std::tolower(c));
        }
    }
    return true;
}

bool isStatusZero(const json& j) {
    auto it = j.find("status");
    if (it == j.end()) return false;
    return (it->is_string() && it->get_ref<const std::string&>() == "0") ||
           (it->is_number_integer() && it->get<int>() == 0);
}

json makeReply(const char* status, std::string message) {
    return json{{"status", status}, {"message", std::move(message)}};
}

} // namespace

// ---------------------------------------------------------------------------
// Server
// ---------------------------------------------------------------------------

Server::Server(net::io_context& ioc, ServerOptions options, DatabaseInitializer& db)
    : ioc_(ioc),
      options_(std::move(options)),
      db_(db),
      ctx_(ssl::context::tls_server),
      acceptor_(ioc),
      activeSessions_(std::make_shared<std::size_t>(0)) {
    ctx_.set_options(ssl::context::default_workarounds | ssl::context::no_sslv2 |
                     ssl::context::no_sslv3 | ssl::context::no_tlsv1 |
                     ssl::context::no_tlsv1_1 | ssl::context::single_dh_use |
                     ssl::context::no_compression);
    SSL_CTX_set_min_proto_version(ctx_.native_handle(), TLS1_2_VERSION);
    // Forward-secret AEAD suites only for TLS 1.2 (TLS 1.3 suites are secure by default).
    if (SSL_CTX_set_cipher_list(ctx_.native_handle(),
                                "ECDHE+AESGCM:ECDHE+CHACHA20:!aNULL:!eNULL:!MD5:!SHA1:!DSS") != 1) {
        throw std::runtime_error("failed to configure TLS cipher list");
    }

    if (!options_.keyPassword.empty()) {
        ctx_.set_password_callback(
            [pw = options_.keyPassword](std::size_t, ssl::context::password_purpose) { return pw; });
    }
    ctx_.use_certificate_chain_file(options_.certFile);
    ctx_.use_private_key_file(options_.keyFile, ssl::context::pem);
    // Clients authenticate with the shared connection key, not certificates.
    ctx_.set_verify_mode(ssl::verify_none);

    tcp::endpoint endpoint(net::ip::make_address(options_.bindAddress), options_.port);
    acceptor_.open(endpoint.protocol());
    // Must be set before bind() to take effect.
    acceptor_.set_option(net::socket_base::reuse_address(true));
    acceptor_.bind(endpoint);
    acceptor_.listen(net::socket_base::max_listen_connections);
}

void Server::run() {
    log() << "SERVER STARTED on " << acceptor_.local_endpoint() << std::endl;
    doAccept();
}

void Server::doAccept() {
    acceptor_.async_accept(ioc_, [this](beast::error_code ec, tcp::socket socket) {
        if (ec == net::error::operation_aborted) return;
        if (ec) {
            log() << "Accept error: " << ec.message() << std::endl;
        } else if (*activeSessions_ >= options_.maxClients) {
            log() << "Connection refused: client limit (" << options_.maxClients << ") reached" << std::endl;
            beast::error_code ignored;
            socket.close(ignored);
        } else {
            std::make_shared<ClientSession>(std::move(socket), ctx_, options_, db_, activeSessions_)->start();
        }
        doAccept();
    });
}

// ---------------------------------------------------------------------------
// ClientSession
// ---------------------------------------------------------------------------

ClientSession::ClientSession(tcp::socket&& socket, ssl::context& ctx, const ServerOptions& options,
                             DatabaseInitializer& db, std::shared_ptr<std::size_t> activeSessions)
    : ws_(std::move(socket), ctx),
      authTimer_(ws_.get_executor()),
      options_(options),
      db_(db),
      activeSessions_(std::move(activeSessions)) {
    ++*activeSessions_;
    beast::error_code ec;
    auto ep = beast::get_lowest_layer(ws_).socket().remote_endpoint(ec);
    peer_ = ec ? std::string("unknown") : ep.address().to_string() + ":" + std::to_string(ep.port());
}

ClientSession::~ClientSession() {
    --*activeSessions_;
    log() << "Session closed: " << peer_ << (boundMac_.empty() ? "" : " (" + boundMac_ + ")") << std::endl;
}

void ClientSession::start() {
    // Bound the TLS handshake so half-open connections cannot pin resources.
    beast::get_lowest_layer(ws_).expires_after(options_.authTimeout);
    ws_.next_layer().async_handshake(
        ssl::stream_base::server,
        beast::bind_front_handler(&ClientSession::onTlsHandshake, shared_from_this()));
}

void ClientSession::onTlsHandshake(beast::error_code ec) {
    if (ec) return logError(ec, "TLS handshake failed");

    beast::get_lowest_layer(ws_).expires_never(); // websocket timeouts take over
    websocket::stream_base::timeout timeouts{};
    timeouts.handshake_timeout = options_.authTimeout;
    timeouts.idle_timeout = options_.idleTimeout;
    timeouts.keep_alive_pings = true;
    ws_.set_option(timeouts);
    ws_.set_option(websocket::stream_base::decorator([](websocket::response_type& res) {
        res.set(beast::http::field::server, "MonitoringServer");
    }));
    ws_.read_message_max(options_.maxMessageBytes);

    ws_.async_accept(beast::bind_front_handler(&ClientSession::onWsAccept, shared_from_this()));
}

void ClientSession::onWsAccept(beast::error_code ec) {
    if (ec) return logError(ec, "WebSocket handshake failed");
    log() << "Client connected: " << peer_ << std::endl;

    authTimer_.expires_after(options_.authTimeout);
    authTimer_.async_wait([weak = weak_from_this()](beast::error_code ec) {
        if (auto self = weak.lock()) self->onAuthTimeout(ec);
    });
    doRead();
}

void ClientSession::onAuthTimeout(beast::error_code ec) {
    if (ec == net::error::operation_aborted || authenticated_) return;
    log() << "Authentication timeout: " << peer_ << std::endl;
    closing_ = true;
    beast::error_code ignored;
    beast::get_lowest_layer(ws_).socket().shutdown(tcp::socket::shutdown_both, ignored);
    beast::get_lowest_layer(ws_).close();
}

void ClientSession::doRead() {
    ws_.async_read(buffer_, beast::bind_front_handler(&ClientSession::onRead, shared_from_this()));
}

void ClientSession::onRead(beast::error_code ec, std::size_t) {
    if (ec) {
        if (!closing_) logError(ec, "Read failed");
        return;
    }
    std::string message = beast::buffers_to_string(buffer_.data());
    buffer_.consume(buffer_.size());

    if (!authenticated_) {
        handleAuth(message);
    } else {
        handleMetrics(message);
    }
    if (!closing_) doRead();
}

void ClientSession::handleAuth(const std::string& message) {
    if (keysEqual(message, options_.authKey)) {
        authenticated_ = true;
        authTimer_.cancel();
        log() << "Client authorized: " << peer_ << std::endl;
        send(makeReply("1", "Success"));
    } else {
        log() << "Invalid connection key from " << peer_ << std::endl;
        closing_ = true;
        send(makeReply("-1", "Invalid connection key"), /*closeAfter=*/true);
    }
}

void ClientSession::handleMetrics(const std::string& message) {
    const json payload = json::parse(message, nullptr, /*allow_exceptions=*/false);

    auto reject = [this](const std::string& why) {
        log() << "Rejected message from " << peer_ << ": " << why << std::endl;
        if (++invalidMessages_ >= kMaxInvalidMessages) {
            closing_ = true;
            send(makeReply("-2", "Too many invalid messages"), true);
        } else {
            send(makeReply("-2", "Invalid payload: " + why));
        }
    };

    if (payload.is_discarded() || !payload.is_object()) return reject("malformed JSON");

    if (isStatusZero(payload)) {
        log() << "Client requested disconnect: " << peer_ << std::endl;
        closing_ = true;
        if (writeQueue_.empty()) closeGracefully();
        else closeAfterFlush_ = true;
        return;
    }

    SystemSample s;
    if (!readString(payload, "hostname", kMaxHostname, s.hostname)) return reject("hostname");
    if (!readString(payload, "macAddress", 17, s.macAddress) || !normalizeMac(s.macAddress))
        return reject("macAddress");
    if (!readString(payload, "ipAddress", 45, s.ipAddress)) return reject("ipAddress");
    beast::error_code ipEc;
    net::ip::make_address(s.ipAddress, ipEc);
    if (ipEc) return reject("ipAddress");
    if (!readPercent(payload, "cpu", s.cpu)) return reject("cpu");
    if (!readPercent(payload, "ram", s.ram)) return reject("ram");
    if (!readPercent(payload, "hddUtilization", s.hdd)) return reject("hddUtilization");
    if (!readString(payload, "netstate", kMaxNetState, s.networkState)) return reject("netstate");
    if (!readIdle(payload, s.idleTime)) return reject("idleTime");

    // A session reports for exactly one machine; stops one key holder from
    // interleaving data for arbitrary hosts on the same connection.
    if (boundMac_.empty()) {
        boundMac_ = s.macAddress;
    } else if (boundMac_ != s.macAddress) {
        return reject("macAddress changed during session");
    }

    if (!db_.insertSystemInformation(s)) {
        send(makeReply("-1", "Server could not store data"));
        return;
    }

    std::ostringstream line;
    line << std::fixed << std::setprecision(1) << s.hostname << " (" << s.macAddress << ", " << s.ipAddress
         << ")  CPU " << s.cpu << "%  RAM " << s.ram << "%  HDD " << s.hdd << "%  net " << s.networkState;
    log() << line.str() << std::endl;

    std::string reply = "Received message successfully";
    const double t = options_.alertThreshold;
    std::ostringstream thr;
    thr << std::setprecision(3) << t;
    if (s.cpu > t) reply += "\nCPU usage exceeds " + thr.str() + "%.";
    if (s.ram > t) reply += "\nRAM usage exceeds " + thr.str() + "%.";
    if (s.hdd > t) reply += "\nHDD utilization exceeds " + thr.str() + "%.";
    send(makeReply("1", std::move(reply)));
}

void ClientSession::send(json reply, bool closeAfter) {
    if (closeAfter) closeAfterFlush_ = true;
    writeQueue_.push_back(reply.dump());
    if (writeQueue_.size() == 1) doWrite();
}

void ClientSession::doWrite() {
    ws_.text(true);
    ws_.async_write(net::buffer(writeQueue_.front()),
                    beast::bind_front_handler(&ClientSession::onWrite, shared_from_this()));
}

void ClientSession::onWrite(beast::error_code ec, std::size_t) {
    if (ec) return logError(ec, "Write failed");
    writeQueue_.pop_front();
    if (!writeQueue_.empty()) {
        doWrite();
    } else if (closeAfterFlush_) {
        closeGracefully();
    }
}

void ClientSession::closeGracefully() {
    closeAfterFlush_ = false;
    ws_.async_close(websocket::close_code::normal, [self = shared_from_this()](beast::error_code) {});
}

void ClientSession::logError(const beast::error_code& ec, const char* what) const {
    if (ec == websocket::error::closed || ec == net::error::eof || ec == ssl::error::stream_truncated ||
        ec == net::error::operation_aborted) {
        log() << "Client disconnected: " << peer_ << std::endl;
    } else if (ec == beast::error::timeout) {
        log() << "Client timed out: " << peer_ << std::endl;
    } else {
        log() << what << " (" << peer_ << "): " << ec.message() << std::endl;
    }
}
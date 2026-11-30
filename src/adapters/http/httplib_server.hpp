#pragma once

#include <memory>
#include <string>
#include <string_view>

#include <cstdint>

#include "adapters/logging/json_log.hpp"
#include "application/http_server.hpp"
#include "core/result.hpp"

namespace leta::http {

/// The HttpServer port on cpp-httplib (ADR-003). The library stays behind Impl: nothing that
/// includes this header sees an httplib type, and httplib.h is compiled into one translation unit
/// of the server.
///
/// Every response it writes carries X-Request-Id (FR-73); every error it writes, including the
/// ones the library raises before any route runs, carries an FR-71 body; every response it writes
/// is logged as one line on `json_log` (FR-65), and so is every exception a handler throws.
class HttplibServer final : public application::HttpServer {
public:
    /// Throws std::invalid_argument when options.worker_threads is 0: a pool of no threads accepts
    /// connections and never serves them. A startup misconfiguration, caught by main (06 §5).
    HttplibServer(const application::HttpServerOptions& options, logging::JsonLog json_log);
    ~HttplibServer() override;
    HttplibServer(const HttplibServer&) = delete;
    HttplibServer& operator=(const HttplibServer&) = delete;
    HttplibServer(HttplibServer&&) = delete;
    HttplibServer& operator=(HttplibServer&&) = delete;

    void add_route(application::HttpMethod method,
                   std::string_view path,
                   application::HttpHandler handler) override;
    [[nodiscard]] core::Result<std::uint16_t> bind(std::string_view host,
                                                   std::uint16_t port) override;
    [[nodiscard]] core::Result<void> run() override;
    void stop() noexcept override;

    /// Serves one request given as raw bytes, as if read from a connection, and returns the raw
    /// response bytes: the library's parser, the routes and every hook above them, with no socket
    /// and no worker thread. For the HTTP fuzz target (NFR-07) and transport tests. Not part of the
    /// port, and not to be called while run() is serving.
    [[nodiscard]] std::string serve_raw(std::string_view request_bytes);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace leta::http

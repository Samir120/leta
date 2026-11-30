#include <exception>
#include <string>
#include <string_view>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "adapters/config/build_info.hpp"
#include "adapters/http/document_routes.hpp"
#include "adapters/http/httplib_server.hpp"
#include "adapters/http/index_routes.hpp"
#include "adapters/http/search_routes.hpp"
#include "adapters/http/system_routes.hpp"
#include "adapters/logging/json_log.hpp"
#include "adapters/storage/in_memory_index_repository.hpp"
#include "application/health_service.hpp"
#include "application/http_server.hpp"
#include "application/index_service.hpp"
#include "application/ingest_service.hpp"
#include "application/search_service.hpp"
#include "core/timestamp.hpp"

namespace {

using leta::logging::JsonLog;
using leta::logging::LogLevel;

constexpr std::string_view VersionFlag = "--version";

// Fixed until FR-63 (M9) brings LETA_* configuration (A6, amended in M1-T1). All interfaces,
// because the container publishes the port; 7700 is the port the API spec, Dockerfile and README
// name.
constexpr std::string_view ListenHost = "0.0.0.0";
constexpr std::uint16_t ListenPort = 7700;

std::string listening_message(std::uint16_t port, std::size_t worker_threads) {
    std::string message{"Listening on "};
    message.append(ListenHost)
        .append(":")
        .append(std::to_string(port))
        .append(" with ")
        .append(std::to_string(worker_threads))
        .append(" worker threads.");
    return message;
}

// The one place the process reads the wall clock; everything else is handed this function.
leta::core::Timestamp system_clock_now() {
    return std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
}

int serve(const JsonLog& json_log) {
    const leta::application::HttpServerOptions options{};
    leta::application::HealthService health;
    // In memory until M7: every index and document is gone when the process exits.
    leta::storage::InMemoryIndexRepository indexes;
    leta::application::IndexService index_service{indexes, system_clock_now};
    leta::application::IngestService ingest_service{indexes, system_clock_now};
    const leta::application::SearchService search_service{indexes};
    // Declared after everything its routes reference, so it is destroyed, and its workers stopped,
    // before any of them.
    leta::http::HttplibServer server{options, json_log};
    leta::http::register_system_routes(server, health);
    leta::http::register_index_routes(server, index_service);
    leta::http::register_document_routes(server, ingest_service);
    leta::http::register_search_routes(server, search_service);

    const auto bound_port = server.bind(ListenHost, ListenPort);
    if (!bound_port) {
        json_log.message(LogLevel::Error, bound_port.error().message);
        return 1;
    }
    // Nothing to restore until M7, so the server is ready as soon as it can accept (FR-60).
    health.mark_available();
    json_log.message(LogLevel::Info, listening_message(*bound_port, options.worker_threads));

    const auto stopped = server.run();
    if (!stopped) {
        json_log.message(LogLevel::Error, stopped.error().message);
        return 1;
    }
    return 0;
}

}  // namespace

int main(int argc, char* argv[]) {
    // A6: no arguments serves; --version identifies the binary (FR-68); anything else is a usage
    // error. Flags and environment proper arrive with FR-63 in M9.
    if (argc == 1) {
        // Everything the server says from here on is a JSON line on stdout (FR-65). --version and
        // the usage line below stay plain text: they are a command's answers, not a server's log.
        const JsonLog json_log{system_clock_now, leta::logging::write_to_stdout};
        try {
            return serve(json_log);
        } catch (const std::exception& error) {
            // Unexpected and unrecoverable at startup, e.g. the worker pool could not be created
            // (06-coding-standards.md §5). main is the boundary that catches it.
            json_log.message(LogLevel::Error, error.what());
            return 1;
        }
    }
    if (argc == 2 && std::string_view{argv[1]} == VersionFlag) {
        std::puts(leta::config::version_line(leta::config::build_info()).c_str());
        return 0;
    }
    static_cast<void>(std::fputs("usage: leta [--version]\n", stderr));
    return 2;
}

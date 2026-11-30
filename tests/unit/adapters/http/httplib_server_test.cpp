#include "adapters/http/httplib_server.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <chrono>

#include <catch2/catch_test_macros.hpp>

#include "adapters/logging/json_log.hpp"
#include "application/http_server.hpp"
#include "core/timestamp.hpp"

namespace {

using leta::application::HttpMethod;
using leta::application::HttpRequest;
using leta::application::HttpResponse;
using leta::application::HttpServerOptions;
using leta::application::path_parameter;
using leta::http::HttplibServer;
using leta::logging::JsonLog;

// 2025-10-09T08:53:20.000Z
constexpr leta::core::Timestamp FixedTime{std::chrono::milliseconds{1'760'000'000'000}};
constexpr const char* LinePrefix =
    R"({"time":"2025-10-09T08:53:20.000Z","level":"info","event":"request","requestId":"test-1",)";

// Answers with its `word` parameter and, as a check, one the route never declared.
HttpResponse echo_parameters(const HttpRequest& request) {
    std::string body{R"({"word":")"};
    body.append(path_parameter(request, "word"))
        .append(R"(","undeclared":")")
        .append(path_parameter(request, "undeclared"))
        .append(R"("})");
    return {.status = 200, .body = std::move(body)};
}

HttpResponse throw_secret(const HttpRequest& /*request*/) {
    throw std::runtime_error{"secret detail"};
}

JsonLog discarding_log() {
    return JsonLog{[] { return FixedTime; }, [](std::string_view /*line*/) {}};
}

// Every line the server logs, in order. `lines` must outlive the server.
JsonLog capturing_log(std::vector<std::string>& lines) {
    return JsonLog{[] { return FixedTime; },
                   [&lines](std::string_view line) { lines.emplace_back(line); }};
}

std::string get(HttplibServer& server, std::string_view path) {
    std::string request{"GET "};
    request.append(path).append(" HTTP/1.1\r\nHost: leta\r\nX-Request-Id: test-1\r\n\r\n");
    return server.serve_raw(request);
}

}  // namespace

TEST_CASE("a {name} segment matches one path segment and reaches the handler by name",
          "[ADR-003]") {
    HttplibServer server{HttpServerOptions{}, discarding_log()};
    server.add_route(HttpMethod::Get, "/echo/{word}/tail", echo_parameters);
    const std::string response = get(server, "/echo/hello/tail");
    CHECK(response.starts_with("HTTP/1.1 200 OK\r\n"));
    CHECK(response.ends_with(R"({"word":"hello","undeclared":""})"));
}

TEST_CASE("a path with a segment too many or too few matches no route", "[FR-71][FR-73]") {
    HttplibServer server{HttpServerOptions{}, discarding_log()};
    server.add_route(HttpMethod::Get, "/echo/{word}/tail", echo_parameters);
    for (const std::string_view path : {"/echo/hello/tail/more", "/echo/tail"}) {
        CAPTURE(path);
        const std::string response = get(server, path);
        CHECK(response.starts_with("HTTP/1.1 404 Not Found\r\n"));
        CHECK(response.find("X-Request-Id: ") != std::string::npos);
        CHECK(response.ends_with(
            R"({"code":"route_not_found","message":"No route matches this method and path.","type":"not_found"})"));
    }
}

TEST_CASE("each response is logged once, with its route as declared, its status and its id",
          "[FR-65][FR-73]") {
    std::vector<std::string> lines;
    HttplibServer server{HttpServerOptions{}, capturing_log(lines)};
    server.add_route(HttpMethod::Get, "/echo/{word}/tail", echo_parameters);
    server.add_route(HttpMethod::Get, "/echo/{word}", echo_parameters);
    static_cast<void>(get(server, "/echo/hello/tail"));
    static_cast<void>(get(server, "/echo/hello"));
    REQUIRE(lines.size() == 2);
    CHECK(lines[0].starts_with(std::string{LinePrefix}
                               + R"("method":"GET","route":"/echo/{word}/tail","status":200,)"));
    CHECK(lines[1].starts_with(std::string{LinePrefix}
                               + R"("method":"GET","route":"/echo/{word}","status":200,)"));
    CHECK(lines[0].find(R"("durationMs":)") != std::string::npos);
    CHECK(lines[0].ends_with("}\n"));
}

TEST_CASE("a response the library makes on its own is logged too, with no route", "[FR-65]") {
    std::vector<std::string> lines;
    HttplibServer server{HttpServerOptions{}, capturing_log(lines)};
    static_cast<void>(get(server, "/nowhere"));
    REQUIRE(lines.size() == 1);
    CHECK(lines[0].starts_with(std::string{LinePrefix}
                               + R"("method":"GET","route":null,"status":404,)"));
}

TEST_CASE("a handler's exception is logged with its detail and id; the client sees none of it",
          "[FR-65][FR-71]") {
    std::vector<std::string> lines;
    HttplibServer server{HttpServerOptions{}, capturing_log(lines)};
    server.add_route(HttpMethod::Get, "/throws", throw_secret);
    const std::string response = get(server, "/throws");
    CHECK(
        response.ends_with(R"({"code":"internal","message":"Internal error.","type":"internal"})"));
    REQUIRE(lines.size() == 2);
    CHECK(
        lines[0]
        == R"({"time":"2025-10-09T08:53:20.000Z","level":"error","event":"message","requestId":"test-1","message":"Unhandled exception in a request handler: secret detail"})"
           "\n");
    CHECK(lines[1].starts_with(std::string{LinePrefix}
                               + R"("method":"GET","route":"/throws","status":500,)"));
}

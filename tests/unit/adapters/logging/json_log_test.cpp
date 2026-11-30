#include "adapters/logging/json_log.hpp"

#include <string>
#include <string_view>
#include <vector>

#include <chrono>

#include <catch2/catch_test_macros.hpp>

#include "core/timestamp.hpp"

namespace {

using leta::logging::JsonLog;
using leta::logging::LogLevel;
using leta::logging::message_line;
using leta::logging::request_line;
using leta::logging::RequestRecord;

// 2025-10-09T08:53:20.000Z
constexpr leta::core::Timestamp FixedTime{std::chrono::milliseconds{1'760'000'000'000}};

}  // namespace

TEST_CASE("a request line carries time, request id, method, route, status and duration",
          "[FR-65]") {
    const RequestRecord record{.request_id = "req-1",
                               .method = "POST",
                               .route = "/indexes/{uid}/search",
                               .status = 200,
                               .duration = std::chrono::microseconds{412}};
    CHECK(
        request_line(FixedTime, record)
        == R"({"time":"2025-10-09T08:53:20.000Z","level":"info","event":"request","requestId":"req-1","method":"POST","route":"/indexes/{uid}/search","status":200,"durationMs":0.412})"
           "\n");
}

TEST_CASE("no matched route, or a method that is not a plain token, is logged as null", "[FR-65]") {
    const RequestRecord record{.request_id = "req-2",
                               .method = R"(GE"T)",
                               .route = "",
                               .status = 404,
                               .duration = std::chrono::microseconds{5}};
    CHECK(
        request_line(FixedTime, record)
        == R"({"time":"2025-10-09T08:53:20.000Z","level":"info","event":"request","requestId":"req-2","method":null,"route":null,"status":404,"durationMs":0.005})"
           "\n");
    const RequestRecord too_long{.request_id = "req-3",
                                 .method = "ABCDEFGHIJKLMNOPQ",
                                 .route = "/health",
                                 .status = 400,
                                 .duration = {}};
    CHECK(request_line(FixedTime, too_long).find(R"("method":null)") != std::string::npos);
}

TEST_CASE("a message line names its level and, when there is one, its request", "[FR-65]") {
    CHECK(
        message_line(FixedTime, LogLevel::Error, "boom", "req-4")
        == R"({"time":"2025-10-09T08:53:20.000Z","level":"error","event":"message","requestId":"req-4","message":"boom"})"
           "\n");
    CHECK(
        message_line(FixedTime, LogLevel::Info, "Listening.", "")
        == R"({"time":"2025-10-09T08:53:20.000Z","level":"info","event":"message","message":"Listening."})"
           "\n");
}

TEST_CASE("message text is escaped and bytes outside ASCII are replaced: the line stays JSON",
          "[FR-65]") {
    CHECK(
        message_line(FixedTime, LogLevel::Error, "a \"b\"\n\xC3\xA4\xFF", "")
        == R"({"time":"2025-10-09T08:53:20.000Z","level":"error","event":"message","message":"a \"b\"\n???"})"
           "\n");
}

TEST_CASE("the log stamps each line with its clock and hands it whole to its sink", "[FR-65]") {
    std::vector<std::string> lines;
    const JsonLog json_log{[] { return FixedTime; },
                           [&lines](std::string_view line) { lines.emplace_back(line); }};
    json_log.message(LogLevel::Info, "one");
    json_log.request({.request_id = "req-5",
                      .method = "GET",
                      .route = "/health",
                      .status = 200,
                      .duration = std::chrono::microseconds{1}});
    REQUIRE(lines.size() == 2);
    CHECK(lines[0] == message_line(FixedTime, LogLevel::Info, "one", ""));
    CHECK(lines[1]
          == request_line(FixedTime,
                          {.request_id = "req-5",
                           .method = "GET",
                           .route = "/health",
                           .status = 200,
                           .duration = std::chrono::microseconds{1}}));
}

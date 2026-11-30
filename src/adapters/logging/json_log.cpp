#include "adapters/logging/json_log.hpp"

#include <algorithm>
#include <exception>
#include <string>
#include <string_view>
#include <utility>

#include <cstddef>
#include <cstdio>

#include "adapters/http/json_duration.hpp"
#include "adapters/http/json_string.hpp"
#include "adapters/http/json_timestamp.hpp"
#include "application/clock.hpp"
#include "core/timestamp.hpp"

namespace leta::logging {

namespace {

// Longer than any method a client has reason to send: anything longer is junk, not a method.
constexpr std::size_t MaxMethodLength = 16;
constexpr unsigned char LastAsciiByte = 0x7F;

std::string_view level_name(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Info:
            return "info";
        case LogLevel::Error:
            return "error";
    }
    std::terminate();
}

// The method is the client's bytes, logged even when the library refused the request line they
// came in. Every method Leta will route is upper-case ASCII letters (RFC 9110 §9), so anything
// else is written as null rather than escaped: a junk request line cannot break or forge a line.
bool is_loggable_method(std::string_view method) noexcept {
    return !method.empty() && method.size() <= MaxMethodLength
           && std::ranges::all_of(method, [](char character) {
                  return character >= 'A' && character <= 'Z';
              });
}

// Text from outside Leta's own code, such as an exception's what(), may hold any bytes, and
// append_json_string needs valid UTF-8. Replacing every byte outside ASCII guarantees it, and
// keeps readable the ASCII messages the standard library and our dependencies write.
std::string ascii_only(std::string_view text) {
    std::string ascii{text};
    std::ranges::replace_if(
        ascii,
        [](char character) { return static_cast<unsigned char>(character) > LastAsciiByte; },
        '?');
    return ascii;
}

void append_string_or_null(std::string& out, std::string_view value) {
    if (value.empty()) {
        out.append("null");
        return;
    }
    http::append_json_string(out, value);
}

// Every line starts the same way, so a reader can filter on level and event knowing nothing else.
std::string line_start(core::Timestamp stamped_at, LogLevel level, std::string_view event) {
    std::string line{R"({"time":)"};
    http::append_json_timestamp(line, stamped_at);
    line.append(R"(,"level":")")
        .append(level_name(level))
        .append(R"(","event":")")
        .append(event)
        .push_back('"');
    return line;
}

}  // namespace

void write_to_stdout(std::string_view line) {
    // Nothing useful to do if stdout fails; the server keeps serving.
    static_cast<void>(std::fwrite(line.data(), 1, line.size(), stdout));
    static_cast<void>(std::fflush(stdout));
}

JsonLog::JsonLog(application::Clock clock, LogSink sink)
    : clock_{std::move(clock)}
    , sink_{std::move(sink)} {}

void JsonLog::request(const RequestRecord& record) const {
    sink_(request_line(clock_(), record));
}

void JsonLog::message(LogLevel level, std::string_view text, std::string_view request_id) const {
    sink_(message_line(clock_(), level, text, request_id));
}

std::string request_line(core::Timestamp stamped_at, const RequestRecord& record) {
    std::string line = line_start(stamped_at, LogLevel::Info, "request");
    line.append(R"(,"requestId":)");
    http::append_json_string(line, record.request_id);  // [A-Za-z0-9._-] by construction (FR-73)
    line.append(R"(,"method":)");
    append_string_or_null(line,
                          is_loggable_method(record.method) ? record.method : std::string_view{});
    line.append(R"(,"route":)");
    append_string_or_null(line, record.route);  // declared in Leta's own code: ASCII
    line.append(R"(,"status":)").append(std::to_string(record.status)).append(R"(,"durationMs":)");
    http::append_json_milliseconds(line, record.duration);
    line.append("}\n");
    return line;
}

std::string message_line(core::Timestamp stamped_at,
                         LogLevel level,
                         std::string_view text,
                         std::string_view request_id) {
    std::string line = line_start(stamped_at, level, "message");
    if (!request_id.empty()) {
        line.append(R"(,"requestId":)");
        http::append_json_string(line, request_id);
    }
    line.append(R"(,"message":)");
    http::append_json_string(line, ascii_only(text));
    line.append("}\n");
    return line;
}

}  // namespace leta::logging

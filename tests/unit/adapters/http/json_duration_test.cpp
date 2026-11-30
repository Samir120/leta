#include "adapters/http/json_duration.hpp"

#include <string>

#include <chrono>

#include <catch2/catch_test_macros.hpp>

namespace {

std::string written(std::chrono::microseconds duration) {
    std::string out;
    leta::http::append_json_milliseconds(out, duration);
    return out;
}

}  // namespace

TEST_CASE("durations are milliseconds with exactly three decimals", "[FR-28]") {
    CHECK(written(std::chrono::microseconds{0}) == "0.000");
    CHECK(written(std::chrono::microseconds{7}) == "0.007");
    CHECK(written(std::chrono::microseconds{42}) == "0.042");
    CHECK(written(std::chrono::microseconds{999}) == "0.999");
    CHECK(written(std::chrono::microseconds{1'000}) == "1.000");
    CHECK(written(std::chrono::microseconds{1'412}) == "1.412");
    CHECK(written(std::chrono::microseconds{12'000'500}) == "12000.500");
}

TEST_CASE("the duration is appended, not assigned", "[FR-28]") {
    std::string out{R"({"processingTimeMs":)"};
    leta::http::append_json_milliseconds(out, std::chrono::microseconds{1'500});
    CHECK(out == R"({"processingTimeMs":1.500)");
}

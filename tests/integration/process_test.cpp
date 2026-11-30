// The leta binary itself, started as its own process: main.cpp's wiring, which nothing else
// exercises, serving the M1 exit demo over real HTTP on its fixed port (A6).

#include <array>
#include <string>
#include <thread>

#include <chrono>
#include <csignal>

#include <catch2/catch_test_macros.hpp>
#include <httplib.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

constexpr const char* Loopback = "127.0.0.1";
constexpr int LetaPort = 7700;  // fixed until FR-63 (M9) brings configuration (A6)
constexpr const char* JsonContentType = "application/json";
constexpr const char* ThreeDocuments =
    R"([{"id":1,"name":"Corsair DDR5 6000"},{"id":2,"name":"MSI B650"},{"id":3,"name":"Kingston Fury DDR5"}])";
constexpr auto StartupDeadline = std::chrono::seconds{10};
constexpr auto PollInterval = std::chrono::milliseconds{50};

// `leta` with no arguments, as its own process, for the life of one test. Stopped with SIGTERM on
// the way out, whether the test passed or a REQUIRE threw: until graceful shutdown (FR-66, M9) the
// default action ends it at once. Its JSON log lines go to the test's own stdout, where ctest shows
// them when the test fails.
class LetaProcess {
public:
    LetaProcess() {
        // LETA_BINARY_PATH is $<TARGET_FILE:leta>, defined by tests/integration/CMakeLists.txt.
        std::string binary{LETA_BINARY_PATH};
        std::array<char*, 2> arguments{binary.data(), nullptr};
        was_spawned_ =
            posix_spawn(&pid_, binary.c_str(), nullptr, nullptr, arguments.data(), environ) == 0;
    }

    ~LetaProcess() {
        if (was_spawned_) {
            static_cast<void>(::kill(pid_, SIGTERM));
            int status = 0;
            // Reaped, so no zombie outlives the test.
            static_cast<void>(::waitpid(pid_, &status, 0));
        }
    }

    LetaProcess(const LetaProcess&) = delete;
    LetaProcess& operator=(const LetaProcess&) = delete;
    LetaProcess(LetaProcess&&) = delete;
    LetaProcess& operator=(LetaProcess&&) = delete;

    [[nodiscard]] bool was_spawned() const noexcept {
        return was_spawned_;
    }

private:
    pid_t pid_{};
    bool was_spawned_{false};
};

bool answers_health(httplib::Client& client) {
    const auto result = client.Get("/health");
    return result && result->status == 200;
}

// leta needs a moment after the spawn to bind; until then every connection is refused.
bool became_healthy(httplib::Client& client) {
    const auto deadline = std::chrono::steady_clock::now() + StartupDeadline;
    while (std::chrono::steady_clock::now() < deadline) {
        if (answers_health(client)) {
            return true;
        }
        std::this_thread::sleep_for(PollInterval);
    }
    return false;
}

}  // namespace

TEST_CASE("the leta binary serves the M1 exit demo over real HTTP", "[FR-60][M1]") {
    httplib::Client client{Loopback, LetaPort};
    client.set_connection_timeout(std::chrono::seconds{1});
    if (answers_health(client)) {
        SKIP("Something already answers on port 7700 (a leta left running?); stop it to run this.");
    }
    const LetaProcess leta;
    REQUIRE(leta.was_spawned());
    INFO("leta did not answer GET /health within 10 s: is port 7700 taken by something else?");
    REQUIRE(became_healthy(client));

    const auto created = client.Post("/indexes", R"({"uid":"products"})", JsonContentType);
    REQUIRE(created);
    CHECK(created->status == 201);
    const auto ingested =
        client.Post("/indexes/products/documents", ThreeDocuments, JsonContentType);
    REQUIRE(ingested);
    CHECK(ingested->status == 200);
    const auto found = client.Post("/indexes/products/search", R"({"q":"B650"})", JsonContentType);
    REQUIRE(found);
    CHECK(found->status == 200);
    CHECK(found->body.starts_with(
        R"({"hits":[{"id":2,"name":"MSI B650"}],"query":"B650","limit":20,"offset":0,"estimatedTotalHits":1,"processingTimeMs":)"));
}

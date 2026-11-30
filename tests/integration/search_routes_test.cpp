#include "adapters/http/search_routes.hpp"

#include <chrono>

#include <catch2/catch_test_macros.hpp>
#include <httplib.h>

#include "adapters/http/document_routes.hpp"
#include "adapters/http/index_routes.hpp"
#include "adapters/storage/in_memory_index_repository.hpp"
#include "application/http_server.hpp"
#include "application/index_service.hpp"
#include "application/ingest_service.hpp"
#include "application/search_service.hpp"
#include "core/timestamp.hpp"
#include "integration/running_server.hpp"

namespace {

using leta::application::HttpServer;
using leta::application::IndexService;
using leta::application::IngestService;
using leta::application::SearchService;
using leta::storage::InMemoryIndexRepository;
using leta::testing::RunningServer;

constexpr const char* JsonContentType = "application/json";
constexpr const char* SearchPath = "/indexes/products/search";
constexpr const char* ThreeDocuments =
    R"([{"id":1,"name":"Corsair DDR5 6000"},{"id":2,"name":"MSI B650"},{"id":3,"name":"Kingston Fury DDR5"}])";

leta::core::Timestamp fixed_clock() {
    return leta::core::Timestamp{std::chrono::milliseconds{1'760'000'000'000}};
}

// Every M1 route over one repository, wired as main wires them. Built before the server and
// destroyed after it. Never declare one const, though misc-const-correctness asks for it: the
// routes change the members through references taken at construction, which it cannot see, and
// changing a const object is undefined behaviour.
struct SearchApi {
    InMemoryIndexRepository repository;
    IndexService indexes{repository, fixed_clock};
    IngestService ingest{repository, fixed_clock};
    SearchService search{repository};
    RunningServer server{[this](HttpServer& routes) {
        leta::http::register_index_routes(routes, indexes);
        leta::http::register_document_routes(routes, ingest);
        leta::http::register_search_routes(routes, search);
    }};
};

}  // namespace

TEST_CASE("the M1 exit demo in process: create, post three documents, search one word, get a hit",
          "[FR-28][FR-70]") {
    SearchApi api;  // NOLINT(misc-const-correctness): see SearchApi
    auto client = api.server.client();
    REQUIRE(client.Post("/indexes", R"({"uid":"products"})", JsonContentType));
    REQUIRE(client.Post("/indexes/products/documents", ThreeDocuments, JsonContentType));
    const auto result = client.Post(SearchPath, R"({"q":"B650"})", JsonContentType);
    REQUIRE(result);
    CHECK(result->status == 200);
    CHECK(result->get_header_value("Content-Type") == JsonContentType);
    CHECK(result->body.starts_with(
        R"({"hits":[{"id":2,"name":"MSI B650"}],"query":"B650","limit":20,"offset":0,"estimatedTotalHits":1,"processingTimeMs":)"));
}

TEST_CASE("searching an index that was never created answers 404 index_not_found", "[FR-71]") {
    SearchApi api;  // NOLINT(misc-const-correctness): see SearchApi
    auto client = api.server.client();
    const auto result = client.Post(SearchPath, R"({"q":"B650"})", JsonContentType);
    REQUIRE(result);
    CHECK(result->status == 404);
    CHECK(
        result->body
        == R"({"code":"index_not_found","message":"Index `products` not found.","type":"not_found"})");
}

TEST_CASE("a search body not sent as JSON is refused before the route runs", "[FR-70]") {
    SearchApi api;  // NOLINT(misc-const-correctness): see SearchApi
    auto client = api.server.client();
    const auto result = client.Post(SearchPath, R"({"q":"B650"})", "text/plain");
    REQUIRE(result);
    CHECK(result->status == 400);
    CHECK(result->body.starts_with(R"({"code":"malformed_request")"));
}

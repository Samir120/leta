#include "adapters/http/search_routes.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <chrono>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "adapters/storage/in_memory_index_repository.hpp"
#include "application/http_server.hpp"
#include "application/index_repository.hpp"
#include "application/ingest_service.hpp"
#include "application/search_service.hpp"
#include "core/document.hpp"
#include "core/error.hpp"
#include "core/index_metadata.hpp"
#include "core/index_uid.hpp"
#include "core/timestamp.hpp"

namespace {

using leta::application::HttpResponse;
using leta::application::IngestService;
using leta::application::MatchPage;
using leta::application::SearchQuery;
using leta::application::SearchService;
using leta::core::Document;
using leta::core::ErrorCode;
using leta::core::IndexUid;
using leta::core::Timestamp;
using leta::http::parse_search_request;
using leta::http::search_response;
using leta::http::search_result_json;
using leta::storage::InMemoryIndexRepository;

Timestamp fixed_clock() {
    return Timestamp{std::chrono::milliseconds{1'760'000'000'000}};
}

leta::core::Error error_for(std::string_view body) {
    const auto query = parse_search_request(body);
    REQUIRE_FALSE(query);
    return query.error();
}

void add_three_products(InMemoryIndexRepository& repository) {
    std::vector<Document> documents;
    documents.push_back(Document{.source = R"({"id":1,"name":"Corsair DDR5"})",
                                 .searchable_text = {"Corsair DDR5"}});
    documents.push_back(
        Document{.source = R"({"id":2,"name":"MSI B650"})", .searchable_text = {"MSI B650"}});
    documents.push_back(Document{.source = R"({"id":3,"name":"Kingston DDR5"})",
                                 .searchable_text = {"Kingston DDR5"}});
    IngestService ingest{repository, fixed_clock};
    // Called outside REQUIRE: the macro repeats its argument in a branch that never runs, and
    // clang-tidy reads that copy as a use of `documents` after the move.
    const auto added = ingest.add_documents(
        {.uid = IndexUid::parse("products").value(), .documents = std::move(documents)});
    REQUIRE(added);
}

}  // namespace

TEST_CASE("an empty search body takes every default: empty q, limit 20, offset 0", "[FR-27]") {
    const auto query = parse_search_request("{}");
    REQUIRE(query);
    CHECK(query->q.empty());
    CHECK(query->window.limit == 20);
    CHECK(query->window.offset == 0);
}

TEST_CASE("q, limit and offset are read as sent, in any order", "[FR-27]") {
    const auto query = parse_search_request(R"({"offset":40,"q":"DDR5","limit":5})");
    REQUIRE(query);
    CHECK(query->q == "DDR5");
    CHECK(query->window.limit == 5);
    CHECK(query->window.offset == 40);
}

TEST_CASE("limit and offset at the edges of FR-27's ranges are accepted", "[FR-27]") {
    const auto largest = parse_search_request(R"({"limit":1000,"offset":10000})");
    REQUIRE(largest);
    CHECK(largest->window.limit == 1000);
    CHECK(largest->window.offset == 10'000);
    const auto smallest = parse_search_request(R"({"limit":1,"offset":0})");
    REQUIRE(smallest);
    CHECK(smallest->window.limit == 1);
    CHECK(smallest->window.offset == 0);
}

TEST_CASE("a limit outside 1 to 1000, or not an integer, is an invalid search parameter",
          "[FR-27]") {
    const std::string limit =
        GENERATE(as<std::string>{}, "0", "1001", "-1", "2.5", R"("5")", "null", "true", "[5]");
    CAPTURE(limit);
    const auto error = error_for(R"({"limit":)" + limit + "}");
    CHECK(error.code == ErrorCode::InvalidSearchParameter);
    CHECK(error.message == "Search parameter `limit` must be an integer from 1 to 1000.");
}

TEST_CASE("an offset outside 0 to 10 000, or not an integer, is an invalid search parameter",
          "[FR-27]") {
    const std::string offset = GENERATE(as<std::string>{}, "10001", "-1", "0.5", R"("0")");
    CAPTURE(offset);
    const auto error = error_for(R"({"offset":)" + offset + "}");
    CHECK(error.code == ErrorCode::InvalidSearchParameter);
    CHECK(error.message == "Search parameter `offset` must be an integer from 0 to 10000.");
}

TEST_CASE("q must be a string", "[M1]") {
    const std::string q = GENERATE(as<std::string>{}, "null", "5", R"(["DDR5"])");
    CAPTURE(q);
    const auto error = error_for(R"({"q":)" + q + "}");
    CHECK(error.code == ErrorCode::InvalidSearchParameter);
    CHECK(error.message == "Search parameter `q` must be a string.");
}

TEST_CASE("a field the spec does not define is refused, named", "[FR-72]") {
    const auto error = error_for(R"({"q":"DDR5","query":"DDR5"})");
    CHECK(error.code == ErrorCode::UnknownField);
    CHECK(error.message == "Unknown field `query`.");
}

TEST_CASE("spec fields M1 does not implement, and v2's reserved ones, are refused by name",
          "[M1]") {
    const std::string field = GENERATE(as<std::string>{},
                                       "attributesToRetrieve",
                                       "attributesToHighlight",
                                       "highlightPreTag",
                                       "highlightPostTag",
                                       "filter",
                                       "facets",
                                       "sort");
    CAPTURE(field);
    const auto error = error_for(R"({")" + field + R"(":null})");
    CHECK(error.code == ErrorCode::InvalidSearchParameter);
    CHECK(error.message
          == "Search parameter `" + field + "` is not supported by this version of Leta.");
}

TEST_CASE("a repeated field is refused rather than guessed at", "[M1]") {
    const auto error = error_for(R"({"q":"DDR5","q":"B650"})");
    CHECK(error.code == ErrorCode::MalformedRequest);
    CHECK(error.message == "Field `q` appears more than once.");
}

TEST_CASE("a body that is not exactly one JSON object is malformed", "[M1]") {
    const std::string body = GENERATE(as<std::string>{},
                                      "",
                                      "not json",
                                      "[]",
                                      R"("DDR5")",
                                      "{",
                                      R"({"q":"DDR5"} trailing)");
    CAPTURE(body);
    CHECK(error_for(body).code == ErrorCode::MalformedRequest);
}

TEST_CASE("the response carries each hit's stored bytes and every SearchResponse field",
          "[FR-28]") {
    const SearchQuery query{.q = "DDR5", .window = {.offset = 0, .limit = 2}};
    const MatchPage page{.sources = {R"({"id":1})", R"({"id": 3})"}, .total_matches = 7};
    CHECK(
        search_result_json(query, page, std::chrono::microseconds{1'412})
        == R"({"hits":[{"id":1},{"id": 3}],"query":"DDR5","limit":2,"offset":0,"estimatedTotalHits":7,"processingTimeMs":1.412})");
}

TEST_CASE("no hits is an empty array, and the query is echoed JSON-escaped", "[FR-28]") {
    const SearchQuery query{.q = R"(a "b")", .window = {.offset = 40, .limit = 20}};
    const MatchPage page{.sources = {}, .total_matches = 0};
    CHECK(
        search_result_json(query, page, std::chrono::microseconds{42})
        == R"({"hits":[],"query":"a \"b\"","limit":20,"offset":40,"estimatedTotalHits":0,"processingTimeMs":0.042})");
}

TEST_CASE("POST /indexes/{uid}/search answers 200 with the documents containing the word",
          "[FR-28]") {
    InMemoryIndexRepository repository;
    add_three_products(repository);
    const SearchService search{repository};
    const HttpResponse response = search_response(search, "products", R"({"q":"DDR5"})");
    CHECK(response.status == 200);
    CHECK(response.body.starts_with(
        R"({"hits":[{"id":1,"name":"Corsair DDR5"},{"id":3,"name":"Kingston DDR5"}],"query":"DDR5","limit":20,"offset":0,"estimatedTotalHits":2,"processingTimeMs":)"));
}

TEST_CASE("searching an index that does not exist is 404 index_not_found and creates nothing",
          "[FR-71]") {
    InMemoryIndexRepository repository;
    const SearchService search{repository};
    const HttpResponse response = search_response(search, "products", "{}");
    CHECK(response.status == 404);
    CHECK(
        response.body
        == R"({"code":"index_not_found","message":"Index `products` not found.","type":"not_found"})");
    CHECK(repository.add({.uid = IndexUid::parse("products").value(),
                          .primary_key = std::nullopt,
                          .created_at = Timestamp{},
                          .updated_at = Timestamp{}}));
}

TEST_CASE("a search under a uid outside FR-01's alphabet is refused before the body is read",
          "[FR-01]") {
    const InMemoryIndexRepository repository;
    const SearchService search{repository};
    const HttpResponse response = search_response(search, "bad.uid", "not json");
    CHECK(response.status == 400);
    CHECK(response.body.starts_with(R"({"code":"invalid_index_uid")"));
}

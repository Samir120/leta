#include "application/search_service.hpp"

#include <string>
#include <utility>
#include <vector>

#include <chrono>

#include <catch2/catch_test_macros.hpp>

#include "adapters/storage/in_memory_index_repository.hpp"
#include "application/index_repository.hpp"
#include "application/ingest_service.hpp"
#include "core/document.hpp"
#include "core/error.hpp"
#include "core/index_uid.hpp"
#include "core/timestamp.hpp"

namespace {

using leta::application::IngestService;
using leta::application::SearchQuery;
using leta::application::SearchService;
using leta::core::Document;
using leta::core::ErrorCode;
using leta::core::IndexUid;
using leta::core::Timestamp;
using leta::storage::InMemoryIndexRepository;

constexpr const char* CorsairSource = R"({"id":1,"name":"Corsair DDR5"})";
constexpr const char* MsiSource = R"({"id":2,"name":"MSI B650"})";
constexpr const char* KingstonSource = R"({"id":3,"name":"Kingston DDR5"})";

Timestamp fixed_clock() {
    return Timestamp{std::chrono::milliseconds{1'760'000'000'000}};
}

// "products" with three documents, sent through ingest as POST /indexes/{uid}/documents sends them.
void add_three_products(InMemoryIndexRepository& repository) {
    std::vector<Document> documents;
    documents.push_back(Document{.source = CorsairSource, .searchable_text = {"Corsair DDR5"}});
    documents.push_back(Document{.source = MsiSource, .searchable_text = {"MSI B650"}});
    documents.push_back(Document{.source = KingstonSource, .searchable_text = {"Kingston DDR5"}});
    IngestService ingest{repository, fixed_clock};
    // Called outside REQUIRE: the macro repeats its argument in a branch that never runs, and
    // clang-tidy reads that copy as a use of `documents` after the move.
    const auto added = ingest.add_documents(
        {.uid = IndexUid::parse("products").value(), .documents = std::move(documents)});
    REQUIRE(added);
}

std::vector<std::string> hits_for(const SearchService& search, std::string q) {
    const auto page =
        search.search(IndexUid::parse("products").value(), SearchQuery{.q = std::move(q)});
    REQUIRE(page);
    return page->sources;
}

}  // namespace

TEST_CASE("a one-word query finds every document containing the word", "[M1]") {
    InMemoryIndexRepository repository;
    add_three_products(repository);
    const SearchService search{repository};
    CHECK(hits_for(search, "DDR5") == std::vector<std::string>{CorsairSource, KingstonSource});
    CHECK(hits_for(search, "B650") == std::vector<std::string>{MsiSource});
}

TEST_CASE("a query of several words finds the documents containing all of them", "[M1]") {
    InMemoryIndexRepository repository;
    add_three_products(repository);
    const SearchService search{repository};
    CHECK(hits_for(search, "Corsair DDR5") == std::vector<std::string>{CorsairSource});
    CHECK(hits_for(search, "DDR5 B650").empty());
}

TEST_CASE("the query is split like the documents: surrounding whitespace means nothing", "[M1]") {
    InMemoryIndexRepository repository;
    add_three_products(repository);
    const SearchService search{repository};
    CHECK(hits_for(search, " \tB650\n") == std::vector<std::string>{MsiSource});
}

TEST_CASE("an empty or blank query returns every document in insertion order", "[M1]") {
    InMemoryIndexRepository repository;
    add_three_products(repository);
    const SearchService search{repository};
    const std::vector<std::string> everything{CorsairSource, MsiSource, KingstonSource};
    CHECK(hits_for(search, "") == everything);
    CHECK(hits_for(search, "   ") == everything);
}

TEST_CASE("the window is applied after matching, and the total is the whole match count",
          "[FR-27][FR-28]") {
    InMemoryIndexRepository repository;
    add_three_products(repository);
    const SearchService search{repository};
    const auto page = search.search(IndexUid::parse("products").value(),
                                    {.q = "DDR5", .window = {.offset = 1, .limit = 1}});
    REQUIRE(page);
    CHECK(page->sources == std::vector<std::string>{KingstonSource});
    CHECK(page->total_matches == 2);
}

TEST_CASE("searching an index that does not exist fails with index_not_found", "[M1]") {
    const InMemoryIndexRepository repository;
    const SearchService search{repository};
    const auto page = search.search(IndexUid::parse("products").value(), {.q = "DDR5"});
    REQUIRE_FALSE(page);
    CHECK(page.error().code == ErrorCode::IndexNotFound);
}

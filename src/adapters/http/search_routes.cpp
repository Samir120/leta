#include "adapters/http/search_routes.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <chrono>
#include <cstddef>
#include <cstdint>

#include <simdjson.h>

#include "adapters/http/error_response.hpp"
#include "adapters/http/json_duration.hpp"
#include "adapters/http/json_string.hpp"
#include "application/http_server.hpp"
#include "application/index_repository.hpp"
#include "application/search_service.hpp"
#include "core/error.hpp"
#include "core/index_uid.hpp"
#include "core/result.hpp"

namespace leta::http {

namespace {

using application::MatchPage;
using application::SearchQuery;
using core::ErrorCode;

constexpr std::string_view QueryField = "q";
constexpr std::string_view LimitField = "limit";
constexpr std::string_view OffsetField = "offset";
// SearchRequest fields of 02-api-spec.yaml that M1 does not implement — retrieval lists (FR-29,
// M6) and highlighting (FR-30, M10) — and the three v1 reserves for v2 (FR-32). Refused by name
// rather than ignored: a client that asks for `_formatted` and silently gets none has a bug it
// cannot see.
constexpr std::array<std::string_view, 7> UnsupportedFields{"attributesToRetrieve",
                                                            "attributesToHighlight",
                                                            "highlightPreTag",
                                                            "highlightPostTag",
                                                            "filter",
                                                            "facets",
                                                            "sort"};
constexpr std::string_view UidParameter = "uid";
constexpr const char* NotJson = "The request body is not valid JSON.";
constexpr int OkStatus = 200;

// The body as read so far. Fields arrive in any order, each at most once; one left empty takes its
// default in to_query().
struct SearchFields {
    std::optional<std::string> q;
    std::optional<std::size_t> limit;
    std::optional<std::size_t> offset;
};

auto malformed(std::string message) {
    return core::failure(ErrorCode::MalformedRequest, std::move(message));
}

// Echoing a field name is safe: iterate() has already validated the whole body as UTF-8.
auto invalid_parameter(std::string_view field_name, std::string_view problem) {
    std::string message{"Search parameter `"};
    message.append(field_name).append("` ").append(problem).append(".");
    return core::failure(ErrorCode::InvalidSearchParameter, std::move(message));
}

// A repeated key is legal JSON with no agreed meaning; refusing it beats guessing which one won.
auto appears_more_than_once(std::string_view field_name) {
    std::string message{"Field `"};
    message.append(field_name).append("` appears more than once.");
    return malformed(std::move(message));
}

auto unknown_field(std::string_view field_name) {
    std::string message{"Unknown field `"};
    message.append(field_name).append("`.");
    return core::failure(ErrorCode::UnknownField, std::move(message));
}

core::Result<std::string> read_query_text(simdjson::ondemand::value& value) {
    std::string_view text;
    if (value.get_string().get(text) != simdjson::SUCCESS) {
        return invalid_parameter(QueryField, "must be a string");
    }
    return std::string{text};  // copied out of the parser's buffer (ADR-004)
}

// get_uint64() refuses what is not a non-negative integer — a sign, a fraction, a string — before
// the range is checked, so one message covers both.
core::Result<std::size_t> read_count(simdjson::ondemand::value& value,
                                     std::string_view field_name,
                                     std::size_t minimum,
                                     std::size_t maximum) {
    std::uint64_t count = 0;
    if (value.get_uint64().get(count) != simdjson::SUCCESS || count < minimum || count > maximum) {
        std::string problem{"must be an integer from "};
        problem.append(std::to_string(minimum)).append(" to ").append(std::to_string(maximum));
        return invalid_parameter(field_name, problem);
    }
    return count;
}

// Fills `slot` with what `read` returns, the first time only.
template <typename Value, typename Read>
core::Result<void> read_once(std::optional<Value>& slot, std::string_view field_name, Read read) {
    if (slot) {
        return appears_more_than_once(field_name);
    }
    auto result = read();
    if (!result) {
        return core::failure(result.error());
    }
    slot = std::move(*result);
    return {};
}

core::Result<void> read_field(simdjson::ondemand::field& field, SearchFields& fields) {
    std::string_view key;
    if (field.unescaped_key().get(key) != simdjson::SUCCESS) {
        return malformed(NotJson);
    }
    simdjson::ondemand::value& value = field.value();
    if (key == QueryField) {
        return read_once(fields.q, key, [&value] { return read_query_text(value); });
    }
    if (key == LimitField) {
        return read_once(fields.limit, key, [&value] {
            return read_count(value, LimitField, 1, application::MaxSearchLimit);
        });
    }
    if (key == OffsetField) {
        return read_once(fields.offset, key, [&value] {
            return read_count(value, OffsetField, 0, application::MaxSearchOffset);
        });
    }
    if (std::ranges::find(UnsupportedFields, key) != UnsupportedFields.end()) {
        return invalid_parameter(key, "is not supported by this version of Leta");
    }
    return unknown_field(key);
}

core::Result<SearchFields> read_fields(simdjson::ondemand::object& object) {
    SearchFields fields;
    for (auto field_result : object) {
        simdjson::ondemand::field field;
        // get() exists only on an rvalue result in simdjson 5.0.4 (A18).
        if (std::move(field_result).get(field) != simdjson::SUCCESS) {
            return malformed(NotJson);
        }
        if (auto read = read_field(field, fields); !read) {
            return core::failure(read.error());
        }
    }
    return fields;
}

SearchQuery to_query(SearchFields fields) {
    return SearchQuery{.q = std::move(fields.q).value_or(std::string{}),
                       .window = {.offset = fields.offset.value_or(0),
                                  .limit = fields.limit.value_or(application::DefaultSearchLimit)}};
}

}  // namespace

core::Result<SearchQuery> parse_search_request(std::string_view body) {
    // Copied into a padded buffer like every body (A18): simdjson may read past the input's end.
    const simdjson::padded_string padded{body};
    simdjson::ondemand::parser parser;
    simdjson::ondemand::document document;
    if (parser.iterate(padded).get(document) != simdjson::SUCCESS) {
        return malformed(NotJson);
    }
    simdjson::ondemand::object object;
    if (document.get_object().get(object) != simdjson::SUCCESS) {
        return malformed("The request body must be a JSON object.");
    }
    auto fields = read_fields(object);
    if (!fields) {
        return core::failure(fields.error());
    }
    // On demand reads only what it is asked for. This is what refuses `{"q":"a"} trailing`.
    if (!document.at_end()) {
        return malformed(NotJson);
    }
    return to_query(std::move(*fields));
}

std::string search_result_json(const SearchQuery& query,
                               const MatchPage& page,
                               std::chrono::microseconds processing_time) {
    std::string body{R"({"hits":[)"};
    bool is_first_hit = true;
    for (const std::string& source : page.sources) {
        if (!is_first_hit) {
            body.push_back(',');
        }
        is_first_hit = false;
        // Written as stored: ingest read every byte of it, so it is valid JSON (A18, ADR-004).
        body.append(source);
    }
    body.append(R"(],"query":)");
    append_json_string(body, query.q);  // valid UTF-8: it came through the parser
    body.append(R"(,"limit":)")
        .append(std::to_string(query.window.limit))
        .append(R"(,"offset":)")
        .append(std::to_string(query.window.offset))
        .append(R"(,"estimatedTotalHits":)")
        .append(std::to_string(page.total_matches))
        .append(R"(,"processingTimeMs":)");
    append_json_milliseconds(body, processing_time);
    body.push_back('}');
    return body;
}

application::HttpResponse search_response(const application::SearchService& service,
                                          std::string_view uid,
                                          std::string_view body) {
    // processingTimeMs is a duration read at this edge (A19).
    const auto started = std::chrono::steady_clock::now();
    const auto index_uid = core::IndexUid::parse(uid);
    if (!index_uid) {
        return error_response(index_uid.error());
    }
    const auto query = parse_search_request(body);
    if (!query) {
        return error_response(query.error());
    }
    const auto page = service.search(*index_uid, *query);
    if (!page) {
        return error_response(page.error());
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - started);
    return {.status = OkStatus, .body = search_result_json(*query, *page, elapsed)};
}

void register_search_routes(application::HttpServer& server,
                            const application::SearchService& service) {
    server.add_route(application::HttpMethod::Post,
                     "/indexes/{uid}/search",
                     [&service](const application::HttpRequest& request) {
                         return search_response(service,
                                                application::path_parameter(request, UidParameter),
                                                request.body);
                     });
}

}  // namespace leta::http

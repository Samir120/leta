#pragma once

#include <string>
#include <string_view>

#include <chrono>

#include "application/http_server.hpp"
#include "application/index_repository.hpp"
#include "application/search_service.hpp"
#include "core/result.hpp"

namespace leta::http {

/// Reads a POST /indexes/{uid}/search body: a JSON object with any of `q` (a string), `limit` (an
/// integer from 1 to 1000) and `offset` (an integer from 0 to 10 000), each at most once (FR-27,
/// 02-api-spec.yaml SearchRequest). Fails with UnknownField naming a field the spec does not
/// define (FR-72); with InvalidSearchParameter naming a field of the wrong type or out of range, or
/// one the spec defines that M1 does not implement or v1 reserves for v2; with MalformedRequest for
/// anything else that is not exactly such an object. Public so that it can be fuzzed (NFR-07).
[[nodiscard]] core::Result<application::SearchQuery> parse_search_request(std::string_view body);

/// The SearchResponse object of 02-api-spec.yaml. Each hit is written as the bytes stored for it
/// (ADR-004).
[[nodiscard]] std::string search_result_json(const application::SearchQuery& query,
                                             const application::MatchPage& page,
                                             std::chrono::microseconds processing_time);

/// The whole of POST /indexes/{uid}/search once the transport has checked the Content-Type: 200
/// with the SearchResponse, or the FR-71 error. `uid` is the path segment as received.
[[nodiscard]] application::HttpResponse search_response(const application::SearchService& service,
                                                        std::string_view uid,
                                                        std::string_view body);

/// Registers POST /indexes/{uid}/search. `service` must outlive `server`: the route holds a
/// reference to it.
void register_search_routes(application::HttpServer& server,
                            const application::SearchService& service);

}  // namespace leta::http

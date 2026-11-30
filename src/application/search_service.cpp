#include "application/search_service.hpp"

#include <string_view>
#include <vector>

#include "application/index_repository.hpp"
#include "core/index_uid.hpp"
#include "core/result.hpp"
#include "core/whitespace_tokenizer.hpp"

namespace leta::application {

SearchService::SearchService(const IndexRepository& repository)
    : repository_{repository} {}

core::Result<MatchPage> SearchService::search(const core::IndexUid& uid,
                                              const SearchQuery& query) const {
    // FR-20: the query is tokenised the way the documents were, so a term can only miss for a
    // reason the tokenizer can see. The views point into query.q, which outlives the call.
    const std::vector<std::string_view> terms = core::split_on_whitespace(query.q);
    return repository_.get().find_matches(uid, terms, query.window);
}

}  // namespace leta::application

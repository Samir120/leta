#pragma once

#include <functional>
#include <string>

#include <cstddef>

#include "application/index_repository.hpp"
#include "core/index_uid.hpp"
#include "core/result.hpp"

namespace leta::application {

/// FR-27's pagination: the limit when none is sent, and the largest limit and offset accepted.
/// Every search route checks a request against these before it builds a SearchQuery.
inline constexpr std::size_t DefaultSearchLimit = 20;
inline constexpr std::size_t MaxSearchLimit = 1000;
inline constexpr std::size_t MaxSearchOffset = 10'000;

/// A search after the adapter has read it: the SearchRequest fields M1 implements. Retrieval lists,
/// highlighting and v2's filter, facets and sort are refused by the adapter, not carried here.
struct SearchQuery {
    std::string q;
    PageWindow window{.offset = 0, .limit = DefaultSearchLimit};
};

/// Search. M1: the query is split by the same throwaway tokenizer as the documents were, and
/// matches the documents that contain every term exactly, in insertion order. M2 brings the real
/// tokenizer, M3 the inverted index and partial matches, M4 prefix and typos, M5 ranking.
class SearchService {
public:
    /// `repository` must outlive the service.
    explicit SearchService(const IndexRepository& repository);

    /// One page of hits and the total match count. Fails with IndexNotFound when no index is
    /// named `uid`.
    [[nodiscard]] core::Result<MatchPage> search(const core::IndexUid& uid,
                                                 const SearchQuery& query) const;

private:
    std::reference_wrapper<const IndexRepository> repository_;
};

}  // namespace leta::application

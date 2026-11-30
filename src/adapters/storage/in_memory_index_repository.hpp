#pragma once

#include <functional>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "application/index_repository.hpp"
#include "core/document.hpp"
#include "core/exact_match_index.hpp"
#include "core/index_metadata.hpp"
#include "core/index_uid.hpp"
#include "core/result.hpp"

namespace leta::storage {

/// The IndexRepository until persistence (M7): a map in process memory, gone when the process
/// exits.
///
/// One mutex guards it. ADR-007's single indexer takes over document data in M3 and index metadata
/// in M7, when a create becomes a WAL record. Until then this lock is all of the concurrency, and
/// it lives here rather than in the services so that swapping the store swaps the locking with it.
/// It serialises every ingest, tokenizing included, and searches take it too: a search waits for an
/// ingest in flight. Fine for the walking skeleton; NFR-05 (reads never block writes) is exactly
/// what ADR-007's snapshots bring.
class InMemoryIndexRepository final : public application::IndexRepository {
public:
    [[nodiscard]] core::Result<void> add(const core::IndexMetadata& index) override;
    [[nodiscard]] core::Result<core::IndexMetadata> add_documents(
        const core::IndexMetadata& index_if_missing,
        std::vector<core::Document> documents) override;
    [[nodiscard]] core::Result<application::MatchPage> find_matches(
        const core::IndexUid& uid,
        std::span<const std::string_view> terms,
        application::PageWindow window) const override;

private:
    // An index and its documents together, so one lookup under one lock finds both.
    struct StoredIndex {
        core::IndexMetadata metadata;
        core::ExactMatchIndex documents;  // throwaway (M1), see core/exact_match_index.hpp
    };

    mutable std::mutex mutex_;  // mutable: a search changes nothing, but still takes the lock
    // std::less<> lets find() take the uid's string_view without building a std::string.
    std::map<std::string, StoredIndex, std::less<>> indexes_;
};

}  // namespace leta::storage

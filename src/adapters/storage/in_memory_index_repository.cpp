#include "adapters/storage/in_memory_index_repository.hpp"

#include <algorithm>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <cstddef>

#include "application/index_repository.hpp"
#include "core/doc_id.hpp"
#include "core/document.hpp"
#include "core/error.hpp"
#include "core/exact_match_index.hpp"
#include "core/index_metadata.hpp"
#include "core/index_uid.hpp"
#include "core/result.hpp"

namespace leta::storage {

namespace {

// Safe to echo: a uid is ASCII letters, digits, `_` and `-` by construction (FR-01).
std::string already_exists_message(const core::IndexUid& uid) {
    std::string message{"Index `"};
    message.append(uid.value()).append("` already exists.");
    return message;
}

// Worded as 02-api-guide.md §6 shows it. Safe to echo, as above.
std::string not_found_message(const core::IndexUid& uid) {
    std::string message{"Index `"};
    message.append(uid.value()).append("` not found.");
    return message;
}

// The stored bytes of the matches inside `window`, copied: the caller reads them after the lock is
// released, when the next add() may already have moved what a view would point into.
std::vector<std::string> sources_in_window(const core::ExactMatchIndex& documents,
                                           std::span<const core::DocId> matches,
                                           application::PageWindow window) {
    const std::size_t first = std::min(window.offset, matches.size());
    const std::size_t count = std::min(window.limit, matches.size() - first);
    std::vector<std::string> sources;
    sources.reserve(count);
    for (const core::DocId document_id : matches.subspan(first, count)) {
        sources.emplace_back(documents.source(document_id));
    }
    return sources;
}

}  // namespace

core::Result<void> InMemoryIndexRepository::add(const core::IndexMetadata& index) {
    const std::scoped_lock lock{mutex_};
    // try_emplace is the check and the insert in one call, under one lock: the IndexRepository
    // contract that two concurrent creates of one uid cannot both succeed.
    const bool is_new = indexes_
                            .try_emplace(std::string{index.uid.value()},
                                         StoredIndex{.metadata = index, .documents = {}})
                            .second;
    if (!is_new) {
        return core::failure(core::ErrorCode::IndexAlreadyExists,
                             already_exists_message(index.uid));
    }
    return {};
}

core::Result<core::IndexMetadata> InMemoryIndexRepository::add_documents(
    const core::IndexMetadata& index_if_missing,
    std::vector<core::Document> documents) {
    const std::scoped_lock lock{mutex_};
    // try_emplace inserts only when the uid is free, so finding and creating are one step under the
    // lock: a concurrent POST /indexes either sees this index or creates it first.
    StoredIndex& stored =
        indexes_
            .try_emplace(std::string{index_if_missing.uid.value()},
                         StoredIndex{.metadata = index_if_missing, .documents = {}})
            .first->second;
    for (core::Document& document : documents) {
        stored.documents.add(std::move(document));
    }
    return stored.metadata;
}

core::Result<application::MatchPage> InMemoryIndexRepository::find_matches(
    const core::IndexUid& uid,
    std::span<const std::string_view> terms,
    application::PageWindow window) const {
    const std::scoped_lock lock{mutex_};
    const auto found = indexes_.find(uid.value());
    if (found == indexes_.end()) {
        return core::failure(core::ErrorCode::IndexNotFound, not_found_message(uid));
    }
    const core::ExactMatchIndex& documents = found->second.documents;
    const std::vector<core::DocId> matches = documents.documents_containing_all(terms);
    return application::MatchPage{.sources = sources_in_window(documents, matches, window),
                                  .total_matches = matches.size()};
}

}  // namespace leta::storage

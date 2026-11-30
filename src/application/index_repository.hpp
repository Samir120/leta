#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <cstddef>

#include "core/document.hpp"
#include "core/index_metadata.hpp"
#include "core/index_uid.hpp"
#include "core/result.hpp"

namespace leta::application {

/// Which slice of a search's matches to return: skip `offset`, then at most `limit` (FR-27).
struct PageWindow {
    std::size_t offset{};
    std::size_t limit{};
};

/// One page of a search's matches, copied out of the repository.
struct MatchPage {
    std::vector<std::string> sources;  // each hit's stored bytes (ADR-004), in result order
    std::size_t total_matches{};       // before the window was applied: estimatedTotalHits (FR-28)
};

/// Where indexes live: their metadata and, since M1-T3, their documents (ADR-001: application owns
/// the port, adapters/storage implements it). In memory until M7; from then each change is a WAL
/// record (ADR-009) behind this same interface.
///
/// Called from every HTTP worker at once: implementations must be safe for that.
class IndexRepository {
public:
    IndexRepository() = default;
    IndexRepository(const IndexRepository&) = delete;
    IndexRepository& operator=(const IndexRepository&) = delete;
    IndexRepository(IndexRepository&&) = delete;
    IndexRepository& operator=(IndexRepository&&) = delete;
    virtual ~IndexRepository() = default;

    /// Stores `index` under its uid. When the uid is taken, fails with IndexAlreadyExists and
    /// stores nothing. Check and insert are one atomic step: two concurrent creates of one uid
    /// cannot both succeed.
    [[nodiscard]] virtual core::Result<void> add(const core::IndexMetadata& index) = 0;

    /// Adds `documents`, in order, to the index named `index_if_missing.uid`, first storing
    /// `index_if_missing` when no index has that uid: POST /indexes/{uid}/documents creates a
    /// missing index (02-api-spec.yaml). Lookup, creation and insertion are one atomic step, as in
    /// add(). Returns the index's metadata as stored: the existing index's, when there was one.
    [[nodiscard]] virtual core::Result<core::IndexMetadata> add_documents(
        const core::IndexMetadata& index_if_missing,
        std::vector<core::Document> documents) = 0;

    /// The documents of the index named `uid` whose searchable text contains every one of `terms`,
    /// in insertion order, cut to `window`. Fails with IndexNotFound when no index has that uid,
    /// and creates nothing: unlike ingest, search never makes an index. What it returns is a copy,
    /// taken atomically with respect to every write, so nothing points into the repository after.
    [[nodiscard]] virtual core::Result<MatchPage> find_matches(
        const core::IndexUid& uid,
        std::span<const std::string_view> terms,
        PageWindow window) const = 0;
};

}  // namespace leta::application

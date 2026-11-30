#include "core/exact_match_index.hpp"

#include <algorithm>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <cstddef>
#include <cstdint>

#include "core/doc_id.hpp"
#include "core/document.hpp"
#include "core/whitespace_tokenizer.hpp"

namespace leta::core {

DocId ExactMatchIndex::add(Document document) {
    // 2^32 documents is far past what NFR-04's memory allows on one host; M3's DocumentStore owns
    // the real bound.
    const DocId document_id{static_cast<std::uint32_t>(sources_.size())};
    for (const std::string& text : document.searchable_text) {
        for (const std::string_view word : split_on_whitespace(text)) {
            record(word, document_id);
        }
    }
    sources_.push_back(std::move(document.source));
    return document_id;
}

std::size_t ExactMatchIndex::document_count() const noexcept {
    return sources_.size();
}

std::span<const DocId> ExactMatchIndex::documents_containing(std::string_view term) const {
    const auto found = postings_.find(term);
    if (found == postings_.end()) {
        return {};
    }
    return found->second;
}

std::vector<DocId> ExactMatchIndex::documents_containing_all(
    std::span<const std::string_view> terms) const {
    if (terms.empty()) {
        return all_documents();
    }
    const std::span<const DocId> first = documents_containing(terms.front());
    std::vector<DocId> matches{first.begin(), first.end()};
    for (const std::string_view term : terms.subspan(1)) {
        std::vector<DocId> narrowed;
        // Every list ascends, because ids are assigned in insertion order, so one merge pass
        // intersects two of them and keeps that order.
        std::ranges::set_intersection(matches,
                                      documents_containing(term),
                                      std::back_inserter(narrowed));
        matches = std::move(narrowed);
    }
    return matches;
}

std::string_view ExactMatchIndex::source(DocId document_id) const {
    return sources_.at(static_cast<std::size_t>(document_id));
}

void ExactMatchIndex::record(std::string_view term, DocId document_id) {
    std::vector<DocId>& documents = postings_[std::string{term}];
    // Ids only grow, so a word repeated within one document can only find its own id at the back.
    if (documents.empty() || documents.back() != document_id) {
        documents.push_back(document_id);
    }
}

std::vector<DocId> ExactMatchIndex::all_documents() const {
    std::vector<DocId> documents;
    documents.reserve(sources_.size());
    for (std::uint32_t position = 0; position < sources_.size(); ++position) {
        documents.push_back(DocId{position});
    }
    return documents;
}

}  // namespace leta::core

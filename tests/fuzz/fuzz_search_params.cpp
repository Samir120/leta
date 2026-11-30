// libFuzzer target: POST /indexes/{uid}/search bodies (NFR-07, 05-quality-strategy.md §6). Beyond
// the sanitizers' property — no crash, no leak, no undefined behaviour, whatever the bytes — it
// checks that a body the parser accepts always lands inside FR-27's bounds.

#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "adapters/http/search_routes.hpp"
#include "application/search_service.hpp"
#include "fuzz/fuzz_input.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const auto query = leta::http::parse_search_request(leta::fuzzing::as_text(data, size));
    if (query
        && (query->window.limit < 1 || query->window.limit > leta::application::MaxSearchLimit
            || query->window.offset > leta::application::MaxSearchOffset)) {
        std::abort();  // libFuzzer reports it as a crash and saves the input
    }
    return 0;
}

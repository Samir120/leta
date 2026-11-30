#pragma once

#include <string>

#include <chrono>

namespace leta::http {

/// Appends `duration` as a JSON number of milliseconds to the microsecond: "1.412", "0.042". The
/// shape of a search's `processingTimeMs` (FR-28) and the log's `durationMs` (FR-65): a search
/// takes well under a millisecond, so whole milliseconds would read 0.
///
/// Precondition: `duration` is not negative, as no difference of two steady_clock readings, later
/// minus earlier, is.
void append_json_milliseconds(std::string& out, std::chrono::microseconds duration);

}  // namespace leta::http

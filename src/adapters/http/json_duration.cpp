#include "adapters/http/json_duration.hpp"

#include <string>

#include <chrono>

namespace leta::http {

void append_json_milliseconds(std::string& out, std::chrono::microseconds duration) {
    const std::chrono::microseconds::rep total = duration.count();
    const std::chrono::microseconds::rep fraction = total % 1000;
    out.append(std::to_string(total / 1000)).push_back('.');
    // Always three digits, so 42 µs reads 0.042 and not 0.42.
    if (fraction < 100) {
        out.push_back('0');
    }
    if (fraction < 10) {
        out.push_back('0');
    }
    out.append(std::to_string(fraction));
}

}  // namespace leta::http

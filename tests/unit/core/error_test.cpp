#include "core/error.hpp"

#include <catch2/catch_test_macros.hpp>

namespace {

using leta::core::error_type;
using leta::core::ErrorCode;
using leta::core::ErrorType;

}  // namespace

TEST_CASE("codes a client fixes by changing its request are invalid_request errors", "[FR-71]") {
    CHECK(error_type(ErrorCode::MalformedRequest) == ErrorType::InvalidRequest);
    CHECK(error_type(ErrorCode::PayloadTooLarge) == ErrorType::InvalidRequest);
    CHECK(error_type(ErrorCode::InvalidIndexUid) == ErrorType::InvalidRequest);
    CHECK(error_type(ErrorCode::UnknownField) == ErrorType::InvalidRequest);
    CHECK(error_type(ErrorCode::InvalidSearchParameter) == ErrorType::InvalidRequest);
    CHECK(error_type(ErrorCode::IndexAlreadyExists) == ErrorType::InvalidRequest);
}

TEST_CASE("route_not_found and index_not_found are not_found errors", "[FR-71]") {
    CHECK(error_type(ErrorCode::RouteNotFound) == ErrorType::NotFound);
    CHECK(error_type(ErrorCode::IndexNotFound) == ErrorType::NotFound);
}

TEST_CASE("internal is an internal error", "[FR-71]") {
    CHECK(error_type(ErrorCode::Internal) == ErrorType::Internal);
}

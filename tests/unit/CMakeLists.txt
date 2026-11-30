# leta_tests — the one Catch2 executable for unit and property tests (ADR-006). The tree under
# tests/unit/ mirrors src/: the test for src/adapters/config/build_info.cpp is
# tests/unit/adapters/config/build_info_test.cpp. Sources are listed, never globbed, so adding a
# test is a visible edit here.
#
# Every TEST_CASE carries its requirement ID as a tag (NFR-14):
#
#   ./build/debug/bin/leta_tests "[FR-68]"      # everything covering one requirement
#   ./build/debug/bin/leta_tests --list-tags    # what the coverage check (M0-T6) reads

add_executable(leta_tests
    adapters/config/build_info_test.cpp
    adapters/http/content_type_test.cpp
    adapters/http/document_routes_test.cpp
    adapters/http/error_response_test.cpp
    adapters/http/httplib_server_test.cpp
    adapters/http/index_routes_test.cpp
    adapters/http/json_duration_test.cpp
    adapters/http/json_string_test.cpp
    adapters/http/json_timestamp_test.cpp
    adapters/http/request_id_test.cpp
    adapters/http/search_routes_test.cpp
    adapters/http/system_routes_test.cpp
    adapters/logging/json_log_test.cpp
    adapters/storage/in_memory_index_repository_test.cpp
    application/health_service_test.cpp
    application/index_service_test.cpp
    application/ingest_service_test.cpp
    application/search_service_test.cpp
    core/error_test.cpp
    core/exact_match_index_test.cpp
    core/index_uid_test.cpp
    core/result_test.cpp
    core/whitespace_tokenizer_test.cpp)
target_link_libraries(leta_tests PRIVATE leta_adapters Catch2::Catch2WithMain)
leta_enable_diagnostics(leta_tests)

# One ctest entry per TEST_CASE, discovered by running the binary once after it links, so a failing
# case appears by name in ctest output instead of as one opaque "leta_tests" failure.
include(Catch)
catch_discover_tests(leta_tests TEST_PREFIX "unit.")

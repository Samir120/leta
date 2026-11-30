# Changelog

All notable changes to Leta are recorded here.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). The versioned surface is the HTTP API
defined in [`docs/02-api-spec.yaml`](docs/02-api-spec.yaml), not the C++ symbols.

Entries reference the requirement IDs they close, e.g. `Prefix matching on the last query term
(FR-22)`, so a release can be checked against [`docs/01-requirements.md`](docs/01-requirements.md).

## [Unreleased]

Pre-alpha. `leta` serves `GET /health`, `POST /indexes`, `POST /indexes/{uid}/documents` and
`POST /indexes/{uid}/search` on port 7700, in memory only; nothing survives a restart yet.
- `POST /indexes/{uid}/documents` adds a JSON array of 1 to 10 000 documents, creating a missing
  index; each document is stored as the exact bytes sent, and its top-level string values are made
  searchable by a placeholder whitespace tokenizer. libFuzzer targets for raw HTTP requests,
  create-index bodies and document batches replay their corpora and fuzz for 20 s on every fuzz
  run (NFR-07).
- `POST /indexes/{uid}/search` answers a `SearchResponse` holding the stored documents that contain
  every word of `q` — exactly and case-sensitively until M2 — paginated by `limit` and `offset`
  (FR-27), with `estimatedTotalHits` and `processingTimeMs` (FR-28). A missing index answers 404
  `index_not_found`; unknown fields 400 `unknown_field` (FR-72); `SearchRequest` fields not yet
  implemented, and v2's `filter`, `facets` and `sort`, 400 `invalid_search_parameter`. A fourth
  fuzz target covers search bodies (NFR-07).
- Each response is logged as one JSON line on stdout with time, request id, method, route, status
  and duration; startup messages and handler exceptions are JSON lines too (FR-65).

### Added
- Specification set: project brief, requirements, OpenAPI 3.1 contract and guide, architecture,
  roadmap, quality strategy, coding standards, ways of working (`docs/`).
- Architecture Decision Records 001–010 (`docs/adr/`), all *Accepted*.
- Repository layout, editor configuration, lint configuration, and public-facing files
  (`README`, `CONTRIBUTING`, `SECURITY`, `LICENSE`, `NOTICE`).
- Build system: CMake presets `debug`, `release`, `asan-ubsan`, `tsan`, `coverage` and `fuzz`, and
  layer targets with a configure-time layering check (ADR-001, ADR-002).
- `leta --version` prints version, commit, build type and compiler (FR-68).
- Test dependencies pinned by hash: Catch2 3.16.0 and, opt-in, Google Benchmark 1.9.5; `tl::expected`
  1.3.1 vendored (ADR-005, ADR-006).
- Continuous integration on GCC 13 and Clang 17, x86-64 and arm64, with sanitizer, coverage, fuzz,
  clang-tidy and clang-format checks.
- Requirement-coverage gate: every Must FR has a test tagged with its ID or a tracked line in
  `tests/untested-requirements.txt`, checked by ctest in every preset (NFR-14).
- Coverage report with an 80 % line-coverage floor on `leta_core` (NFR-14).
- Container image skeleton: multi-stage `Dockerfile` with a non-root distroless runtime, `/data`
  declared as the volume, multi-arch build, and `docker run … leta --version` (FR-67 skeleton,
  NFR-08, ADR-010).
- `leta` with no arguments serves HTTP on `0.0.0.0:7700` through cpp-httplib 0.59.0 behind the
  `HttpServer` port (ADR-003): `GET /health` (FR-60), an FR-71 JSON body on every error the server
  produces, and `X-Request-Id` on every response, echoed or generated (FR-73). Any other argument
  than `--version` prints `usage: leta [--version]` and exits 2.
- `POST /indexes` creates an index in memory and answers 201 with its `uid`, `primaryKey`,
  `createdAt` and `updatedAt`; a taken uid answers 409 `index_already_exists` (FR-01, FR-02 create).
  Every POST body must be sent as `Content-Type: application/json`, or the request is refused with
  400 `malformed_request` (FR-70). Unknown body fields are refused with 400 `unknown_field`,
  naming the field (FR-72, this body). Request bodies are parsed with simdjson 5.0.4, pinned by hash
  (ADR-004).

<!--
Release template — copy for each tag. Delete empty sections.

## [0.1.0] - YYYY-MM-DD

### Added        new features
### Changed      changes to existing behaviour
### Deprecated   features that will be removed
### Removed      features removed in this release
### Fixed        bug fixes
### Security     vulnerability fixes

[Unreleased]: https://github.com/Samir120/leta/compare/v0.1.0...HEAD
[0.1.0]:      https://github.com/Samir120/leta/releases/tag/v0.1.0
-->

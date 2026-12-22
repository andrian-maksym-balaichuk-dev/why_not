# Agent notes

WhyNot: header-only C++17 library that counts which rule rejected each candidate. C++20 and C++23 supported.
CMake 3.20+, no dependencies for consumers, Conan 2 for packaging.

## Layout

- `include/whynot/`: public entry points `tracker.hpp` and `report.hpp`, built from `reason_enum.hpp` (enum rules), `buffered_tracker.hpp` (opt-in),
  `snapshot.hpp` (value copies), `version.hpp`, and `detail/` (`utf8.hpp`, `format.hpp`). Each header compiles alone
  (`tests/header_*.cpp`); add a matching file when adding a header.
- `examples/`: runnable demos; decision logic separate from reporting.
- `tests/`: CTest executables, `tests/consumer` is a clean `find_package` consumer.
- `benchmarks/`: plain `std::chrono` program, opt-in, never pass/fail in CI.
- `cmake/`: shared build settings. Every local target calls `whynot_configure_target`.
- `test_package/`: Conan consumer.

## Commands

```bash
cmake --workflow --preset debug     # configure, build, test
cmake --workflow --preset asan      # ASan + UBSan
cmake --workflow --preset release   # Release with tests, examples, benchmarks
```

Spec commands (Release, install, consumer) are in the README.
On macOS, Homebrew LLVM 21 can hang under ASan; use `CXX=/usr/bin/clang++` with `CXXFLAGS` and `LDFLAGS` unset.

## Code rules

- Public API lives in namespace `whynot`; internals in `whynot::detail`.
- The public API names (`tracker`, `accept`, `reject`, `snapshot`, `to_text`, `to_json`, `.hpp` headers) are fixed by
  the v0.1 contract in `tests/contract.cpp`: snake_case, not PascalCase. Everything else follows the `cpp-code` skill:
  tabs, Allman braces, 120 columns, `m_` private members. Format with `.clang-format`.
- The hot path (`accept`, `reject`) never allocates, locks, formats or reads clocks.
- Every behaviour change comes with a test. Tests use `tests/check.hpp` (stays active in Release), not GoogleTest,
  because the core and its tests carry no dependencies.
- No global allocator overrides in library headers.

## Boundaries

- Ask before changing public API or adding a dependency. License: MIT (`LICENSE`).
- The exported name `whynot::whynot` is the contract with consumers.
- Do not commit, push or release unless asked.

## Checks

Before done: `debug`, `asan` and `release` presets and `clang-format --dry-run --Werror` on `*.hpp` and `*.cpp`. Packaging changes: the install and consumer steps from the README, and `conan create . --build=missing`.

## Agent skills (rule)

Use the [cpp-skills](https://github.com/andrian-maksym-balaichuk-dev/cpp-skills) set for work in this repository. Claude Code enables it from `.claude/settings.json`; Codex and Copilot users install it from that link. Do not add local copies of its skills.

- Do not guess APIs, flags or results: check, or say you don't know.
- Ask when the answer changes what you build. Ask before subagents or repo-wide work.
- Follow this repository's style and rules first; they win over skill defaults.
- Load only the skill the task needs; none for trivial changes.

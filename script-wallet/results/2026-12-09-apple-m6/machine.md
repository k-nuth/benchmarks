# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-09 |
| Machine | Apple M6 (Mac18,5), 12 cores, 24 GB |
| System | macOS 27.0.1 |
| Knuth | 1.10.0, built from the Conan recipe, Release, Apple clang 21.0.0 |
| libauth-rs | commit `be3ed16`, `cargo build --release` (`opt-level = 3`), rustc 1.99.0 |
| Knuth JS-WASM | 4.4.1 (`@knuth/js-wasm`) |
| Libauth | 3.0.0 for the 2023 rules, 3.1.0-next.8 for the 2026 rules |
| Node.js | 24.22.3 |
| Runs | 3 of each harness. Each run reports the median of 7 rounds after one untimed round. |
| Order | Native: one process per library, taking turns to go first from run to run. WebAssembly: both libraries in one process, each round timing both, the one that goes first changing from round to round (recorded as `firstInRound` in the raw files). |

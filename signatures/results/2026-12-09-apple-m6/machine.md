# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-09 |
| Machine | Apple M6 (Mac18,5), 12 cores, 24 GB |
| Graphics | The M6's own, through Metal |
| System | macOS 27.0.1 |
| Knuth | 1.10.0, built from the Conan recipe with its own verifier and Metal (`-o signature_verification=secp256k1_turbo -o secp256k1_gpu=metal`), Release, Apple clang 21.0.0. The verifier has no vector path for ARM processors: on the processor this build verifies with Knuth's libsecp256k1. |
| BCHN | 29.2.0: `src/secp256k1` of the tag `v29.2.0`, built on its own with the options its build system chooses (`-O3`), Apple clang 21.0.0 |
| Signatures | The same file as on the Ryzen: 16,384, SHA-256 `292d87576d752e57b1115765f7d18d72061ba6eab61fe2c66ac2581ecdf08d3b` |
| Runs | 3 of each program, taking turns. Each run reports the median of 9 rounds after one untimed round. |

# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-09 |
| Machine | Apple M6 (Mac18,5), 12 cores, 24 GB |
| System | macOS 27.0.1 |
| Knuth | 1.10.0, built from the Conan recipe with the post-quantum signatures and Metal (`-o hybrid_signatures=True -o signature_verification=secp256k1_turbo -o secp256k1_gpu=metal`), Release, Apple clang 21.0.0. Knuth 1.10.0 verifies this scheme on a graphics card through CUDA only, so the run has the processor rows only; the run of `develop` has the Metal rows. |
| Signatures | 512, each of its own key and message, one in eight damaged |
| Runs | 3. Making a key pair and signing: median of 8, one at a time. Verifying: median of 5 rounds over all the signatures. |

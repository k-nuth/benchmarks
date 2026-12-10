# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-09 |
| Machine | AMD Ryzen 9 9950X3D, 16 cores, 64 GB |
| Graphics card | NVIDIA GeForce RTX 5070 Ti, 16 GB, driver 595.84 |
| System | Linux 7.1 (x86-64), CPU governor `powersave` |
| Knuth | 1.10.0, built from the Conan recipe for the microarchitecture of this machine with its own verifier and CUDA (`-o signature_verification=secp256k1_turbo -o march_strategy=optimized -o secp256k1_gpu=cuda`), Release, GCC 16.2.0, CUDA 13.2 |
| BCHN | 29.2.0: `src/secp256k1` of the tag `v29.2.0`, built on its own with the options its build system chooses (`-O3`, assembly for x86-64), GCC 16.2.0 |
| Signatures | 16,384, written by `libsecp256k1 make 16384` linked with BCHN's library; SHA-256 of the file `292d87576d752e57b1115765f7d18d72061ba6eab61fe2c66ac2581ecdf08d3b` |
| Runs | 3 of each program, taking turns. Each run reports the median of 9 rounds after one untimed round. |

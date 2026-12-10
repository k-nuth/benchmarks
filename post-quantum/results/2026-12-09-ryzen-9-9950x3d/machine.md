# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-09 |
| Machine | AMD Ryzen 9 9950X3D, 16 cores (32 threads), 64 GB |
| Graphics card | NVIDIA GeForce RTX 5070 Ti, 16 GB, driver 595.84 |
| System | Linux 7.1 (x86-64), CPU governor `powersave` |
| Knuth | 1.10.0, built from the Conan recipe for the microarchitecture of this machine with the post-quantum signatures and CUDA (`-o hybrid_signatures=True -o signature_verification=secp256k1_turbo -o march_strategy=optimized -o secp256k1_gpu=cuda`), Release, GCC 16.2.0, CUDA 13.2 |
| Signatures | 512, each of its own key and message, one in eight damaged |
| Runs | 3. Making a key pair and signing: median of 8, one at a time. Verifying: median of 5 rounds over all the signatures, or of 5 batches on the graphics card after one untimed batch. |

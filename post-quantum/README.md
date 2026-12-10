# Post-quantum signatures

Knuth signs and verifies with SLH-DSA-SHA2-128s, the hash-based signature scheme of [FIPS 205](https://csrc.nist.gov/pubs/fips/205/final), on the processor and on a graphics card. SLH-DSA is the name the standard gave to SPHINCS+. It is an option of the build, off by default (`hybrid_signatures`).

This is not a comparison of speed: none of the software the other benchmarks compare Knuth with has a post-quantum signature scheme. BCHN 29.2.0, Libauth 3.1.0-next.8 and libauth-rs at commit `be3ed16` were searched for one (SLH-DSA, SPHINCS+, ML-DSA, Dilithium) and have none. The figures say what Knuth's implementation does.

## Program

[`bench.cpp`](bench.cpp) makes 512 key pairs and signatures from fixed seeds, damages one in eight, and times:

- making a key pair and signing, on one core, one at a time;
- making a key pair and signing on every core;
- verifying on one core, and on every core;
- verifying on the graphics card, a batch at a time.

Every verification has to give the verdict its signature deserves, or the program fails.

## Running it

The program uses the public interface of Knuth (`kth/infrastructure/math/slhdsa.hpp`, `secp256k1_turbo/gpu_slhdsa128s.hpp`) and builds in the place of the benchmark that the Knuth tree already has for this, from a checkout of the release:

```sh
cp bench.cpp <knuth>/src/infrastructure/test/math/slhdsa_gpu_benchmark.cpp
cd <knuth>
conan install . --version 1.10.0 -of build --build=missing -s build_type=Release \
    -o consensus=False -o hybrid_signatures=True -o signature_verification=secp256k1_turbo \
    -o march_strategy=optimized -o secp256k1_gpu=cuda
cmake --preset conan-release -DKTH_SIGNATURE_VERIFICATION=secp256k1_turbo
cmake --build --preset conan-release --target kth_infrastructure_bench_slhdsa_gpu
./build/build/Release/src/infrastructure/kth_infrastructure_bench_slhdsa_gpu 512 64 1024 16384 262144
```

The first argument is the number of distinct signatures; the rest are the batch sizes for the graphics card. `march_strategy=optimized` exists on x86-64 only; Knuth 1.10.0 verifies this scheme on a graphics card through CUDA only, so on a Mac, as without a graphics card, it prints the processor rows only. `develop`, the version after it, verifies it through Metal too (`secp256k1_gpu=metal`).

## Results

| Run | Machine |
|---|---|
| [2026-12-09-ryzen-9-9950x3d](results/2026-12-09-ryzen-9-9950x3d) | AMD Ryzen 9 9950X3D, NVIDIA GeForce RTX 5070 Ti |
| [2026-12-09-apple-m6](results/2026-12-09-apple-m6) | Apple M6, processor only (Knuth 1.10.0) |
| [2026-12-09-apple-m6-develop](results/2026-12-09-apple-m6-develop) | Apple M6, its own graphics through Metal (Knuth `develop`) |

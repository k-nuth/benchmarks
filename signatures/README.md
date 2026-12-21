# Signature verification

How many ECDSA and Schnorr signatures per second each node's verifier checks, on the same signatures.

- **BCHN** verifies with its copy of libsecp256k1, one signature at a time. That library has assembly for x86-64 and no vector or graphics card path.
- **Knuth** has its own verifier, `secp256k1_turbo`, which takes a batch of signatures and checks them several at a time in one vector register of the processor (AVX-512), or on a graphics card (CUDA, Metal). The vector path needs AVX-512 IFMA: there is none for AVX2, SSE or ARM. On a processor without AVX-512 IFMA, as without the verifier, Knuth uses its copy of libsecp256k1, one signature at a time.

Every row of the processor is of one thread, except in the run of BCHN's verifier on several threads. In the rows of a graphics card the processor prepares each batch before the card takes it, as the verifier ships: on one thread for each 1,024 signatures of the batch, up to half the hardware threads of the machine and no more than 8.

## Programs

Both read the same file of signatures and take as input what a node has: the serialized public key, the message hash and the serialized signature.

- [`verifier/libsecp256k1.c`](verifier/libsecp256k1.c) makes the file, from a fixed seed, and verifies its lines one at a time through the public interface of the libsecp256k1 it is linked with: parse the key, parse the signature, verify.
- [`verifier/knuth.cpp`](verifier/knuth.cpp) verifies the lines in batches through the public interface of Knuth's verifier (`secp256k1_turbo/batch_verify.hpp`), once with each way of verifying that the build and the machine have.

Before timing, each checks that every signature of the file is accepted and that a signature over another message is refused.

## Running it

BCHN's libsecp256k1 builds on its own from a checkout of BCHN, once it finds the CMake modules of the tree:

```sh
cp -r cmake src/secp256k1/cmake
cmake -S src/secp256k1 -B secp-build -DCMAKE_BUILD_TYPE=Release -DSECP256K1_BUILD_TEST=OFF
cmake --build secp-build
cc -O2 -pthread -I src/secp256k1/include libsecp256k1.c secp-build/libsecp256k1.a -o bchn
./bchn make 16384 > signatures.tsv
./bchn verify signatures.tsv "BCHN 29.2.0, libsecp256k1"
./bchn verify signatures.tsv "BCHN 29.2.0, libsecp256k1" 32   # on 32 threads at once
```

Knuth's verifier is built from a checkout of the Knuth release, with a C++23 compiler, Conan 2 with Knuth's build helper and configuration, and, for a graphics card, the CUDA toolkit (`secp256k1_gpu=cuda`) or Xcode (`secp256k1_gpu=metal`):

```sh
pip install kthbuild --user --upgrade
conan config install https://github.com/k-nuth/ci-utils/raw/master/conan/config2023.zip
conan install . --version 1.10.0 -of build --build=missing -s build_type=Release \
    -o consensus=False -o signature_verification=secp256k1_turbo \
    -o march_strategy=optimized -o secp256k1_gpu=cuda
cmake --preset conan-release -DKTH_SIGNATURE_VERIFICATION=secp256k1_turbo
cmake --build --preset conan-release --target kth_secp256k1_turbo_bench
```

`march_strategy=optimized` builds for the processor of the machine; the option exists on x86-64 only. That build leaves `libsecp256k1-turbo.a` and Knuth's `libsecp256k1.a` in the build tree. `knuth.cpp` is compiled against them, with the libraries of the graphics runtime that the link line of `kth_secp256k1_turbo_bench` in that tree shows:

```sh
c++ -std=c++23 -O3 -march=native -I src/secp256k1-turbo/include knuth.cpp \
    <build>/src/secp256k1-turbo/libsecp256k1-turbo.a <build>/src/secp256k1/lib/libsecp256k1.a \
    -lcudart_static -lcudadevrt -ldl -lrt -lpthread -o knuth   # with Metal: -framework Metal -framework Foundation
./knuth signatures.tsv 8 64 256 2048 16384
```

The arguments after the file are the batch sizes. Each has to divide the number of signatures of the file, so that every one of them is verified. A size whose last group of 8 would have one or two signatures is left out of the AVX-512 rows, because the verifier gives such a group to libsecp256k1.

Knuth 1.10.0 verifies a batch on the processor when the graphics card fails it, and its public interface does not say which of the two ran. A row of a graphics card that had fallen back would show the rate of the AVX-512 row of the same size. In the published runs the two differ at every size: the card is several times slower at 8 and faster from 2,048 on.

## Results

| Run | Machine |
|---|---|
| [2026-12-21-ryzen-9-9950x3d-bchn-threads](results/2026-12-21-ryzen-9-9950x3d-bchn-threads) | AMD Ryzen 9 9950X3D: BCHN's verifier on 1, 8, 16 and 32 threads |
| [2026-12-09-ryzen-9-9950x3d](results/2026-12-09-ryzen-9-9950x3d) | AMD Ryzen 9 9950X3D, NVIDIA GeForce RTX 5070 Ti |
| [2026-12-09-apple-m6](results/2026-12-09-apple-m6) | Apple M6, its own graphics through Metal |

# Knuth benchmarks

Reproducible measurements of [Knuth](https://github.com/k-nuth/kth), a Bitcoin Cash full node and library, against other Bitcoin Cash software. Each benchmark has the inputs, the programs that measure each side, the versions, and the commands to run it.

## Results

| Benchmark | Compared with | Machine | Knuth is faster by | Details |
|---|---|---|---|---|
| Script and wallet operations, native | [libauth-rs](https://github.com/mainnet-pat/libauth-rs) | AMD Ryzen 9 9950X3D | 1.2× to 4.6×, median 2.6×, over 53 operations | [run](script-wallet/results/2026-12-09-ryzen-9-9950x3d) |
| | | Apple M6 | 1.2× to 4.5×, median 2.6×, over 53 operations | [run](script-wallet/results/2026-12-09-apple-m6) |
| Script and wallet operations, WebAssembly in Node.js | [Libauth](https://github.com/bitauth/libauth) | AMD Ryzen 9 9950X3D | 1.3× to 10.3×, median 2.3×, over 45 operations | [run](script-wallet/results/2026-12-09-ryzen-9-9950x3d) |
| | | Apple M6 | 1.3× to 7.9×, median 2.2×, over 45 operations | [run](script-wallet/results/2026-12-09-apple-m6) |
| Script and wallet operations, WebAssembly in a browser | [Libauth](https://github.com/bitauth/libauth) | AMD Ryzen 9 9950X3D, Chrome | 1.4× to 9.1×, median 2.6×, over 45 operations | [run](script-wallet/results/2026-12-09-ryzen-9-9950x3d) |
| | | Apple M6, Chrome | 1.2× to 8.4×, median 2.5×, over 45 operations | [run](script-wallet/results/2026-12-09-apple-m6) |
| Initial synchronization of mainnet, all blocks kept, each node with its default validation of the old part of the chain, blocks from the same machine | [BCHN](https://bitcoincashnode.org) 29.2.0 | AMD Ryzen 9 9950X3D | 5.2×: 15 min 16 s against 79 min 6 s | [run](sync/results/2026-12-09-ryzen-9-9950x3d) |
| Signature verification on the processor (AVX-512), batches of 2048 | [BCHN](https://bitcoincashnode.org) 29.2.0 (libsecp256k1, one signature at a time) | AMD Ryzen 9 9950X3D | 5.3× for ECDSA, 4.3× for Schnorr | [run](signatures/results/2026-12-09-ryzen-9-9950x3d) |
| Signature verification on a graphics card, batches of 2048 | | AMD Ryzen 9 9950X3D, NVIDIA GeForce RTX 5070 Ti | 77× for ECDSA, 68× for Schnorr | [run](signatures/results/2026-12-09-ryzen-9-9950x3d) |
| Signature verification on a graphics card, batches of 16,384 | | AMD Ryzen 9 9950X3D, NVIDIA GeForce RTX 5070 Ti | 387× for ECDSA, 347× for Schnorr | [run](signatures/results/2026-12-09-ryzen-9-9950x3d) |
| | | Apple M6, through Metal | 19.5× for ECDSA, 15.1× for Schnorr | [run](signatures/results/2026-12-09-apple-m6) |
| Signature verification, Knuth on a graphics card in batches of 16,384, BCHN on every thread | [BCHN](https://bitcoincashnode.org) 29.2.0 (libsecp256k1, one signature at a time on each of 32 threads) | AMD Ryzen 9 9950X3D, NVIDIA GeForce RTX 5070 Ti | 21× for ECDSA, 19× for Schnorr | [run](signatures/results/2026-12-21-ryzen-9-9950x3d-bchn-threads) |
| Transactions taken into the mempool through JSON-RPC, Knuth 1.12 pre, 32 connections | [BCHN](https://bitcoincashnode.org) 29.2.0 | AMD Ryzen 9 9950X3D | 7.9×: 129,425 a second against 16,444 | [run](transactions/results/2026-12-20-ryzen-9-9950x3d-1.12.0-pre) |
| The same, one connection | [BCHN](https://bitcoincashnode.org) 29.2.0 | AMD Ryzen 9 9950X3D | 2.6×: 17,668 a second against 6,862 | [run](transactions/results/2026-12-20-ryzen-9-9950x3d-1.12.0-pre) |
| Transactions taken into the mempool through JSON-RPC, Knuth 1.10.0, one connection | [BCHN](https://bitcoincashnode.org) 29.2.0 | AMD Ryzen 9 9950X3D | 2.2×: 14,314 a second against 6,613 | [run](transactions/results/2026-12-09-ryzen-9-9950x3d) |

Knuth 1.10.0 and Knuth JS-WASM 4.4.1, runs of 2026-12-09, except where a row says 1.12 pre: the development version after 1.11.0, run of 2026-12-20. BCHN on every thread was run on 2026-12-21. Knuth is the faster side in every operation of every script and wallet comparison, on both machines.

The chart has the 27 native operations that verify or evaluate, on the Ryzen. The other 26, debugging, are in the tables of the run.

![Native: Knuth against libauth-rs](script-wallet/results/2026-12-09-ryzen-9-9950x3d/native.svg)

## Post-quantum signatures

Knuth 1.10.0 signs and verifies with SLH-DSA-SHA2-128s (FIPS 205, the standard name of SPHINCS+). BCHN, Libauth and libauth-rs have no post-quantum signature scheme, so there is nothing to compare with; these are Knuth's figures. Details in [`post-quantum`](post-quantum).

| Operation | AMD Ryzen 9 9950X3D, NVIDIA GeForce RTX 5070 Ti | Apple M6 | BCHN | Libauth | libauth-rs |
|---|---|---|---|---|---|
| Sign, one core | 96 ms each | 61 ms each | not implemented | not implemented | not implemented |
| Verify, one core | 10,631 per second | 17,346 per second | not implemented | not implemented | not implemented |
| Verify, every core | 279,716 per second | 134,431 per second | not implemented | not implemented | not implemented |
| Verify, graphics card, batches of 262,144 | 2,856,355 per second | 367,282 per second | not implemented | not implemented | not implemented |

The Ryzen figures are of Knuth 1.10.0 with CUDA; those of the M6 are of `develop`, which verifies through Metal.

## Transactions through each interface of Knuth

Knuth takes transactions through JSON-RPC, gRPC and Cap'n Proto; BCHN through JSON-RPC. The same 250,000 transactions through each, over one connection, on the AMD Ryzen 9 9950X3D. Details in [`transactions`](transactions).

| Interface | Knuth `develop` | BCHN 29.2.0 |
|---|---:|---:|
| JSON-RPC | 14,591 per second | 6,613 per second |
| Cap'n Proto | 15,649 per second | not implemented |
| gRPC | 9,271 per second | not implemented |

## Benchmarks

| Benchmark | Compared with | Status |
|---|---|---|
| [`script-wallet`](script-wallet) | Libauth (WebAssembly) and libauth-rs (native) | Programs, inputs and results published. |
| [`signatures`](signatures) | The signature verifier of [BCHN](https://bitcoincashnode.org) | Programs and results published. |
| [`post-quantum`](post-quantum) | Nothing: no other has it | Program and results published. |
| [`transactions`](transactions) | [BCHN](https://bitcoincashnode.org) | Transactions into the mempool through JSON-RPC, and through Knuth's gRPC and Cap'n Proto: programs and results published. Knuth's programmatic interfaces in preparation. |
| [`sync`](sync) | [BCHN](https://bitcoincashnode.org) | Initial synchronization of mainnet: first runs published, more ways of running the nodes in preparation. |

## Rules these benchmarks follow

- Both sides are given the same inputs, generated once with a fixed seed.
- Before anything is timed, both sides must agree on the answers: every valid spend accepted, a damaged one refused, the same address from the same seed.
- Each library is used through its documented entry points, as an application would use it.
- Every figure comes with the versions of both sides, the machine, and how many runs it is the median of.
- A case one side cannot run is reported as such, not left out.

## License

MIT. See [LICENSE](LICENSE).

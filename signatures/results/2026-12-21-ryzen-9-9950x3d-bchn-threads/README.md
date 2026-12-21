# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-21 |
| Machine | AMD Ryzen 9 9950X3D, 16 cores, 32 threads, 64 GB |
| System | Linux 7.1 (x86-64), CPU governor `powersave` |
| BCHN | 29.2.0: `src/secp256k1` of the tag `v29.2.0`, built on its own with the options its build system chooses (`-O3`, assembly for x86-64), GCC 16.2.0 |
| Signatures | 16,384, the file of the run [2026-12-09-ryzen-9-9950x3d](../2026-12-09-ryzen-9-9950x3d); SHA-256 `292d87576d752e57b1115765f7d18d72061ba6eab61fe2c66ac2581ecdf08d3b` |
| Runs | 3 of each number of threads, taking turns. Each run reports the median of 9 rounds after one untimed round. |

## BCHN's verifier on several threads

`libsecp256k1 verify <file> <name> <threads>`: that many threads verify at once, each one every signature of the file, one at a time. The rate is of all the threads together. Median of the 3 runs.

| Threads | ECDSA, signatures per second | Schnorr, signatures per second |
|---:|---:|---:|
| 1 | 35,698 | 38,520 |
| 8 | 273,817 | 294,853 |
| 16 | 509,495 | 539,054 |
| 32 | 648,158 | 699,647 |

Knuth's verifier on the same machine and file, with the graphics card and batches of 16,384, verified 13,774,105 ECDSA and 13,315,579 Schnorr signatures per second in the run of 2026-12-09: 21 and 19 times the rate of BCHN's on 32 threads.

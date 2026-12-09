# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-09 |
| Machine | AMD Ryzen 9 9950X3D, 16 cores, 64 GB |
| System | Linux 7.1 (x86-64), CPU governor `powersave` |
| Knuth | 1.10.0, built from the Conan recipe for the microarchitecture of this machine (`-o signature_verification=secp256k1_turbo -o march_strategy=optimized -o secp256k1_gpu=cuda`), Release, GCC 16.2.0. `node.mempool_max_mb = 4000`, no peers. |
| BCHN | 29.2.0, the release binary for Linux x86-64. `-maxmempool=4000 -rpcthreads=64 -rpcworkqueue=256 -disablewallet -persistmempool=0`, no peers. |
| Chain | regtest, 503 blocks, made by `chain.py`; both nodes start every run from a copy of it with an empty mempool |
| Transactions | 250,000, the first of the file `generate` made: one input and two outputs, pay-to-public-key-hash, ECDSA, 225 bytes on average, none spending from another |
| Client | `submit.py`, Python 3.14.6, one connection, on the same machine |
| Runs | 3 of each node, taking turns |

## Transactions accepted through JSON-RPC

`sendrawtransaction`, one transaction a call over one connection, 250,000 transactions a run. Median of 3 runs of each node. No transaction was refused in any run.

| | BCHN 29.2.0 | Knuth 1.10.0 | Knuth is faster by |
|---|---:|---:|---:|
| Accepted per second | 6,613 | 14,314 | 2.2× |
| Time for each transaction | 151 µs | 70 µs | |
| Slowest call of the runs | 54 ms | 21 ms | |

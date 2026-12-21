# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-20 |
| Machine | AMD Ryzen 9 9950X3D, 16 cores, 64 GB |
| System | Linux 7.1 (x86-64), CPU governor `powersave` |
| Knuth | 1.12 pre: the development tree after 1.11.0, `master` at `895e72a0` with the pull requests #1172, #1189, #1190, #1193 and #1194 merged into it. Built from the Conan recipe for the microarchitecture of this machine (`-o signature_verification=secp256k1_turbo -o march_strategy=optimized -o secp256k1_gpu=cuda`), Release, GCC 16.2.0. `node.mempool_max_mb = 4000`, no peers. |
| BCHN | 29.2.0, the release binary for Linux x86-64. `-maxmempool=4000 -rpcthreads=64 -rpcworkqueue=256 -disablewallet -persistmempool=0 -checkmempool=0`, no peers. `-checkmempool` is on by default on regtest and off on mainnet. |
| Chain | regtest, 503 blocks, made by `chain.py`; both nodes start every run from a copy of it with an empty mempool |
| Transactions | 250,000, the first of the file `generate` made: one input and two outputs, pay-to-public-key-hash, ECDSA, 225 bytes on average, none spending from another |
| Client | `submit.py`, Python 3.14.6, on the same machine, one process for each connection |
| Runs | 3 of each node and number of connections, taking turns |

## Transactions accepted through JSON-RPC

`sendrawtransaction`, one transaction a call, each connection sending a call after the answer to the one before; 250,000 transactions a run. Median of 3 runs of each node. No transaction was refused in any run. The files are `rpc<connections>-<node>-<run>.json`.

| Connections | BCHN 29.2.0 | Knuth 1.12 pre | Knuth is faster by |
|---:|---:|---:|---:|
| 1 | 6,862 | 17,668 | 2.6× |
| 32 | 16,444 | 129,425 | 7.9× |

Accepted per second. The slowest call of the runs took 48 ms in BCHN and 23 ms in Knuth over one connection, and 57 ms and 20 ms over 32.

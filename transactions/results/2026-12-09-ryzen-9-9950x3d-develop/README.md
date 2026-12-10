# Machine and versions of this run

| | |
|---|---|
| Date | 2026-12-09 |
| Machine | AMD Ryzen 9 9950X3D, 16 cores, 64 GB |
| System | Linux 7.1 (x86-64), CPU governor `powersave` |
| Knuth | `develop`, the version after 1.10.0, in which the gRPC and Cap'n Proto interfaces take transactions too. Three builds of the same source from the Conan recipe, one for each interface (`-o rpc=jsonrpc`, `-o rpc=grpc`, `-o rpc=capnproto`), for the microarchitecture of this machine (`-o signature_verification=secp256k1_turbo -o march_strategy=optimized -o secp256k1_gpu=cuda`), Release, GCC 16.2.0. `node.mempool_max_mb = 4000`, no peers. |
| Chain | regtest, 503 blocks, made by `chain.py`; the node starts every run from a copy of it with an empty mempool |
| Transactions | 250,000, the first of the file `generate` made: one input and two outputs, pay-to-public-key-hash, ECDSA, 225 bytes on average, none spending from another |
| Clients | JSON-RPC: `submit.py`, Python 3.14.6. gRPC: `submit_grpc`, C++, the synchronous client of gRPC 1.84.0. Cap'n Proto: `submit_capnp`, C++, Cap'n Proto 1.5.0. Each over one connection, on the same machine. |
| Runs | 3 of each interface |

## Transactions accepted through each interface of Knuth

One transaction a call over one connection, 250,000 transactions a run. Median of 3 runs. No transaction was refused in any run.

| Interface | Call | Accepted per second | Time for each transaction | Slowest call of the runs |
|---|---|---:|---:|---:|
| JSON-RPC | `sendrawtransaction` | 14,591 | 69 µs | 21 ms |
| gRPC | `SubmitTransaction` | 9,271 | 108 µs | 22 ms |
| Cap'n Proto | `submitTransaction` | 15,649 | 64 µs | 22 ms |

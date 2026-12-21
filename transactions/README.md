# Transactions into a node

How many transactions a second a node validates and takes into its mempool, when they are handed to it as fast as it answers. Knuth against [BCHN](https://bitcoincashnode.org), through JSON-RPC, the interface both have.

Both nodes run on regtest with no peers, start from the same chain and receive the same transactions, in the same order, from the same client.

Knuth has two more interfaces that BCHN does not, gRPC and Cap'n Proto. The same transactions through each of them are a second set of runs.

## Results

| Run | Machine |
|---|---|
| [2026-12-20-ryzen-9-9950x3d-1.12.0-pre](results/2026-12-20-ryzen-9-9950x3d-1.12.0-pre) | AMD Ryzen 9 9950X3D: Knuth 1.12 pre against BCHN 29.2.0, JSON-RPC, 1 and 32 connections |
| [2026-12-09-ryzen-9-9950x3d](results/2026-12-09-ryzen-9-9950x3d) | AMD Ryzen 9 9950X3D: Knuth 1.10.0 against BCHN 29.2.0, JSON-RPC |
| [2026-12-09-ryzen-9-9950x3d-develop](results/2026-12-09-ryzen-9-9950x3d-develop) | AMD Ryzen 9 9950X3D: Knuth `develop`, JSON-RPC, gRPC and Cap'n Proto |

Knuth 1.12 pre takes 2.6 times the transactions BCHN takes over one connection, a call after the answer to the one before, and 7.9 times over 32. Knuth 1.10.0 takes 2.2 times over one.

Among Knuth's interfaces, Cap'n Proto and JSON-RPC take about 15,000 transactions a second each and gRPC 9,300: what takes the time is validating the transaction, not carrying it.

## What is measured

Every transaction goes in its own `sendrawtransaction` call. The node answers a call once the transaction is in its mempool, so the rate is that of transactions decoded, validated against the chain, their signatures verified, and admitted.

The client keeps each connection open and sends a call on it after the answer to the one before. The time is from the first byte sent to the last answer read, with each answer told apart as accepted or refused inside its call, in the three clients alike. The requests are built and the connection is open before the clock starts. A run in which a transaction is refused is not a result.

## The programs

| File | What it does |
|---|---|
| [`generate.cpp`](generate.cpp) | Makes and signs the transactions, with Knuth's library. |
| [`chain.py`](chain.py) | Makes the regtest chain with a BCHN node as the miner, and the file of transactions. |
| [`submit.py`](submit.py) | Sends a file of transactions through JSON-RPC and times it. |
| [`submit_grpc.cpp`](submit_grpc.cpp), [`submit_capnp.cpp`](submit_capnp.cpp) | The same through Knuth's gRPC and Cap'n Proto interfaces. |
| [`run_interface.sh`](run_interface.sh) | One run of one of those two interfaces. |
| [`run.sh`](run.sh) | One run: a node started on a copy of the chain takes the transactions. |
| [`results/summarize.py`](results/summarize.py), [`results/summarize_interfaces.py`](results/summarize_interfaces.py) | Turn the raw files of a run into its tables. |

## Reproducing

It needs a build of Knuth, the BCHN release, Python 3 and curl.

1. **The generator.** It is built as part of Knuth: in a checkout of Knuth configured with its tests, copy `generate.cpp` over `src/domain/bench/sighash/benchmarks.cpp` and build the target `kth_domain_bench_sighash`. The program that results is `generate`.

2. **The chain and the transactions.** Start BCHN on regtest with an empty data directory and make the chain:

   ```sh
   bitcoind -regtest -datadir=$PWD/bchn-seed -daemon -disablewallet -server \
     -rpcport=28443 -port=28444 -bind=127.0.0.1
   python3 chain.py http://127.0.0.1:28443/ bchn-seed/regtest/.cookie ./generate 1000000 work
   ```

   `work/transactions.txt` has the transactions. None of them has been sent to the node.

3. **Knuth with the same chain.** Start Knuth on regtest with that BCHN node as its only peer, wait until `getbestblockhash` answers the hash `chain.py` printed, and stop both nodes:

   ```sh
   mkdir knuth-seed
   printf '%s\n' "db.directory = $PWD/knuth-seed/db" "net.outbound_connections = 0" \
     "net.host_pool_capacity = 0" "net.peer = 127.0.0.1:28444" \
     "rpc.enabled = true" "rpc.bind = 127.0.0.1" "rpc.port = 28543" > knuth-seed/node.cfg
   (cd knuth-seed && kth --network regtest --config node.cfg --init_run)
   ```

4. **The runs.** Each one copies the chain, starts the node with no peers, sends the transactions and deletes the copy:

   ```sh
   head -250000 work/transactions.txt > work/250k.txt
   for run in 1 2 3; do
     ./run.sh bchn  /path/to/bitcoind bchn-seed  work/250k.txt 1 bchn-$run.json
     ./run.sh knuth /path/to/kth      knuth-seed work/250k.txt 1 knuth-$run.json
   done
   ```

   The argument after the file of transactions is the number of connections: 1 here, 32 in the second set of the 1.12 pre run. BCHN runs with `-checkmempool=0`, its default on mainnet; on regtest it is on. The runs of 2026-12-09 were made with it on.

5. **The tables.** Put the files in a directory under `results` with a `machine.md` and run `python3 results/summarize.py <directory>`.

## Knuth's gRPC and Cap'n Proto interfaces

They take transactions in `develop`, the version after 1.10.0. A node is built with one interface (`-o rpc=jsonrpc`, `-o rpc=grpc` or `-o rpc=capnproto`), so there is a build for each.

The clients are built as part of Knuth, like the generator: in the build with gRPC, copy `submit_grpc.cpp` over `src/node/examples/grpc_smoke_client.cpp` and build the target `kth-grpc-smoke-client`; in the one with Cap'n Proto, copy `submit_capnp.cpp` over `src/node/examples/capnp_chain_client.cpp` and build `kth_capnp_chain_client`. Then, with the seed directory of step 3:

```sh
./run_interface.sh /path/to/kth-grpc  ./submit_grpc  knuth-seed work/250k.txt grpc-1.json
./run_interface.sh /path/to/kth-capnp ./submit_capnp knuth-seed work/250k.txt capnp-1.json
./run.sh knuth /path/to/kth-jsonrpc knuth-seed work/250k.txt 1 jsonrpc-1.json
python3 results/summarize_interfaces.py <directory>
```

The three clients are not the same program: the one for JSON-RPC is in Python and the other two in C++, each with the library of its protocol.

## What this does not measure

- The transactions are all of one kind and spend outputs of a small chain. On mainnet the outputs spent are looked up among hundreds of millions, and scripts vary.
- Transactions that arrive from peers, and Knuth's programmatic interfaces, are not in these runs.

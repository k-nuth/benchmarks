# Initial synchronization of mainnet

How long Knuth and [BCHN](https://bitcoincashnode.org) take to go from an empty database to the tip of mainnet, on the same machine, from the same source of blocks.

A node can be run in several ways, and each is a different measurement:

- keeping every block, or pruned;
- validating every block in full, or trusting the old part of the chain the way each node does by default;
- with peers from the public network, or with peers on the same machine or network.

The runs published so far keep the default of each node for the old part of the chain, and take the blocks from a node on the same machine, so that the network is not what is measured. The other combinations are in preparation.

The two defaults are not the same work, and the time of a run includes that difference:

- **Knuth 1.10.0** connects the blocks up to its last checkpoint (height 965,000) by their merkle root only: no scripts, no signatures and no check of each input against the unspent outputs. It builds the set of unspent outputs as it goes. From the next block on it validates in full.
- **BCHN 29.2.0** skips the scripts and signatures of the blocks that come before the block it assumes valid (height 970,893), and checks every input of every block against the unspent outputs, from the first block.

## How a run is done

1. A node that already has the whole chain listens on port 18333 of the machine. The node under test is given 16 connections to it, on 127.0.0.1 to 127.0.0.16, and no other peer.
2. The node under test starts on an empty database, with the configuration recorded for the run.
3. Every 5 seconds the runner asks the node for its heights over JSON-RPC (`getblockchaininfo`) and records them with the memory of the process and the free space of the disk.
4. The node is at the tip when `blocks == headers` and both are at or above the height the chain had before the run, in three samples in a row. The time of the run is the time from starting the process to the last of those three samples.
5. The node is stopped with a signal, and the size of its data on disk is recorded.

[`knuth_sync.py`](knuth_sync.py) and [`bchn_sync.py`](bchn_sync.py) do this; the comment at the top of each says how to call it. For example, with a node holding the whole chain already listening on port 18333:

```sh
export IBD_ROOT=$PWD/records IBD_DATA=/path/with/space

IBD_BINARY=/path/to/kth IBD_MIN_HEIGHT=981014 IBD_OUTBOUND=0 python3 knuth_sync.py knuth-not-pruned \
    chain.full_validation=false net.host_pool_capacity=0 \
    net.peer=127.0.0.1:18333 net.peer=127.0.0.2:18333   # ... to 127.0.0.16

IBD_BINARY=/path/to/bitcoind python3 bchn_sync.py bchn-not-pruned 981014
```

The exact configuration of each published run is in its `.config` file.

## Results

| Run | Machine |
|---|---|
| [2026-12-09-ryzen-9-9950x3d](results/2026-12-09-ryzen-9-9950x3d) | AMD Ryzen 9 9950X3D, 64 GB, NVMe |

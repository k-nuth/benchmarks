# Initial synchronization of mainnet: 2026-12-09-ryzen-9-9950x3d

Each node with its default for the old part of the chain, blocks taken from a node on the same machine over 16 connections. One run of each.

The defaults differ. Knuth 1.10.0 connected the blocks up to its last checkpoint (height 965,000) by their merkle root only, with no scripts, signatures or checks of inputs against the unspent outputs, and validated in full from the next block. BCHN 29.2.0 skipped scripts and signatures before the block it assumes valid (height 970,893) and checked every input of every block against the unspent outputs.

| Node | Blocks kept | Time to the tip | Height reached | Data on disk at the end | Most disk used | Most memory used |
|---|---|---:|---:|---:|---:|---:|
| Knuth 1.10.0 | all | 15 min 16 s (916 s) | 981,016 | 240.7 GB | 240.9 GB | 18.8 GB |
| BCHN 29.2.0 | all | 79 min 6 s (4,746 s) | 981,022 | 253.6 GB | 256.0 GB | 3.2 GB |
| Knuth 1.10.0 | last 288 | 16 min 41 s (1,001 s) | 981,025 | 21.0 GB | 186.7 GB | 19.3 GB |

Keeping all blocks, Knuth reached the tip in 5.2 times less time than BCHN.

Both nodes ran with the settings they ship with, apart from the peers. For BCHN that includes its default database cache (`dbcache`, 450 MB); a run with a larger one is in preparation.

## Machine and versions

| | |
|---|---|
| Date | 2026-12-09 |
| Machine | AMD Ryzen 9 9950X3D, 16 cores, 64 GB |
| Graphics card | NVIDIA GeForce RTX 5070 Ti, 16 GB |
| Disk | Samsung 990 PRO 2 TB (NVMe), btrfs. The node that serves the blocks reads from the same disk. |
| System | Linux 7.1 (x86-64) |
| Knuth | 1.10.0 (tag `v1.10.0`), built from the Conan recipe for the microarchitecture of this machine, with its own signature verifier and the graphics card option (`-o signature_verification=secp256k1_turbo -o march_strategy=optimized -o secp256k1_gpu=cuda`), Release, GCC 16.2.0 |
| BCHN | 29.2.0, the binary of the official release (`v29.2.0-07576013c`) |
| Source of blocks | A Knuth node with the whole chain on the same machine, port 18333, connected to the public network during the runs |

## Files

For each run: `<run>.config` is the configuration the node was given, with the two directories replaced by a placeholder; `<run>.samples.jsonl` has one line every 5 seconds with the heights, the memory of the process (`rss_kb`, in KiB) and the free space of the disk, and has every field the runner wrote but the text of a failed call, which names local paths; `<run>.result.json` is the outcome, where `reached_tip.elapsed_s` is the time in the table and `db_bytes` the data on disk at the end.

- `knuth-not-pruned`
- `bchn-not-pruned`
- `knuth-pruned`

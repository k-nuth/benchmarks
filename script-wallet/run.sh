#!/usr/bin/env bash
# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

# run.sh <output directory> [runs]
#
# Runs every harness, already built as the README says, and writes the raw
# output of run N as knuth-native-N.tsv, libauth-rs-N.tsv and wasm-N.json.
# The two native programs take turns going first.

set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=${1:?usage: run.sh <output directory> [runs]}
runs=${2:-3}
mkdir -p "$out"
out=$(cd "$out" && pwd)
# A directory that already has raw files is refused: the summary takes every
# file it finds, and would mix the runs of two captures.
for old in "$out"/knuth-native-*.tsv "$out"/libauth-rs-*.tsv "$out"/wasm-*.json; do
    if [ -e "$old" ]; then echo "$out already has raw files of a run: $old" >&2; exit 1; fi
done

knuth() { "$here/native/build/Release/knuth_native_bench" "$here/fixtures.tsv" > "$out/knuth-native-$1.tsv"; }
rs() { "$here/libauth-rs/target/release/knuth-bench-libauth-rs" "$here/fixtures.tsv" > "$out/libauth-rs-$1.tsv"; }

for i in $(seq 1 "$runs"); do
    if (( i % 2 )); then knuth "$i"; rs "$i"; else rs "$i"; knuth "$i"; fi
    (cd "$here/wasm" && node run-node.mjs --json > "$out/wasm-$i.json")
done

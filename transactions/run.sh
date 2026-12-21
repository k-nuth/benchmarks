#!/usr/bin/env bash
# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

# One run of the JSON-RPC benchmark: a node started on a copy of the regtest
# chain, with no peers, takes the transactions of a file.
#
#     run.sh knuth|bchn <binary> <seed directory> <transactions file> <connections> <output JSON>
#
# The seed directory is the node's, stopped, with the chain chain.py made: the
# BCHN data directory, or the directory with Knuth's database. It is copied
# for the run and the copy is deleted at the end, so every run starts from the
# same chain and an empty mempool.
set -euo pipefail
node=$1; binary=$2; seed=$3; transactions=$4; connections=$5; output=$6
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/transactions-run.XXXXXX")
port=28643
pid=
# The node is stopped and the copy deleted however the run ends.
cleanup() {
  status=$?
  trap - EXIT
  if [ -n "$pid" ]; then
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
  fi
  rm -rf "$work" || echo "could not delete $work" >&2 || true
  exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

if [ "$node" = bchn ]; then
  cp -r "$seed/." "$work/"
  rm -f "$work/regtest/mempool.dat"
  # No peers and no listening. The mempool limit is raised, as in Knuth below,
  # so that no transaction is evicted, and one thread serves each connection.
  "$binary" -regtest -datadir="$work" -disablewallet -server -listen=0 -connect=0 -persistmempool=0 -checkmempool=0 \
    -maxmempool=4000 -rpcthreads=64 -rpcworkqueue=256 -rpcport=$port > "$work/node.log" 2>&1 &
  pid=$!
  cookie=$work/regtest/.cookie
else
  cp -r "$seed/db" "$work/db"
  printf '%s\n' "db.directory = $work/db" "node.display = log" "net.inbound_connections = 0" \
    "net.outbound_connections = 0" "net.host_pool_capacity = 0" "net.hosts_file = $work/hosts.cache" \
    "node.mempool_max_mb = 4000" \
    "rpc.enabled = true" "rpc.bind = 127.0.0.1" "rpc.port = $port" > "$work/node.cfg"
  (cd "$work" && exec "$binary" --network regtest --config node.cfg > node.log 2>&1) &
  pid=$!
  cookie=$work/.cookie
fi

ask() {
  [ -s "$cookie" ] || return 1
  curl -s --max-time 5 -u "$(cat "$cookie")" -H 'content-type: application/json' \
    -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"$1\",\"params\":[]}" "http://127.0.0.1:$port/" < /dev/null
}
for _ in $(seq 1 60); do
  ask getblockcount 2>/dev/null | grep -q '"result":[0-9]' && break
  sleep 1
done
blocks=$(ask getblockcount)
python3 "$here/submit.py" "http://127.0.0.1:$port/" "$cookie" "$transactions" "$connections" "$output"
echo "blocks: $blocks  mempool after: $(ask getmempoolinfo | cut -c1-70)" >&2

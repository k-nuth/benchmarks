#!/usr/bin/env bash
# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

# One run of Knuth's gRPC or Cap'n Proto interface: a node built with that
# interface, started on a copy of the regtest chain with no peers, takes the
# transactions of a file.
#
#     run_interface.sh <node binary> <client program> <seed directory> <transactions file> <output JSON>
#
# The client is submit_grpc or submit_capnp, the one for the interface the
# node was built with. The seed directory is the one run.sh uses for Knuth.
set -euo pipefail
binary=$1; client=$2; seed=$3; transactions=$4; output=$5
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

cp -r "$seed/db" "$work/db"
printf '%s\n' "db.directory = $work/db" "node.display = log" "net.inbound_connections = 0" \
  "net.outbound_connections = 0" "net.host_pool_capacity = 0" "net.hosts_file = $work/hosts.cache" \
  "node.mempool_max_mb = 4000" \
  "rpc.enabled = true" "rpc.bind = 127.0.0.1" "rpc.port = $port" > "$work/node.cfg"
(cd "$work" && exec "$binary" --network regtest --config node.cfg > node.log 2>&1) &
pid=$!
for _ in $(seq 1 60); do
  [ -s "$work/.cookie" ] && (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null && break
  sleep 1
done
sleep 2
"$client" "$port" "$work/.cookie" "$transactions" > "$output" < /dev/null
cat "$output"

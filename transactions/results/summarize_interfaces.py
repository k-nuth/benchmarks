#!/usr/bin/env python3
# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

"""Turn the raw files of a run of Knuth's interfaces into its table.

    python3 summarize_interfaces.py <run directory>

Reads jsonrpc-N.json, grpc-N.json and capnp-N.json, takes the median across
the runs, and writes README.md in the run directory.
"""
import glob
import json
import os
import statistics
import sys

NAMES = [('jsonrpc', 'JSON-RPC', '`sendrawtransaction`'), ('grpc', 'gRPC', '`SubmitTransaction`'),
         ('capnp', "Cap'n Proto", '`submitTransaction`')]


def main(run):
    lines = ['| Interface | Call | Accepted per second | Time for each transaction | Slowest call of the runs |',
             '|---|---|---:|---:|---:|']
    counts, sizes = set(), set()
    for key, name, call in NAMES:
        runs = [json.load(open(path)) for path in sorted(glob.glob(os.path.join(run, f'{key}-*.json')))]
        counts.add(len(runs))
        if len(runs) == 0 or len(counts) != 1:
            raise SystemExit(f'{len(runs)} runs of {name}: it takes the same number of each interface, and at least one')
        sizes.update(r['transactions'] for r in runs)
        if len(sizes) != 1 or 0 in sizes:
            raise SystemExit(f'the runs of {name} do not have the number of transactions of the others, or have none')
        if any(r['refused'] or r['connections'] != 1 for r in runs):
            raise SystemExit(f'a run of {name} has refused transactions, or more than one connection')
        rate = statistics.median(r['accepted per second'] for r in runs)
        lines.append(f'| {name} | {call} | {rate:,.0f} | {1e6 / rate:,.0f} µs | '
                     f'{max(r["slowest call, ms"] for r in runs):.0f} ms |')
    text = [open(os.path.join(run, 'machine.md')).read().rstrip(), '',
            '## Transactions accepted through each interface of Knuth', '',
            f'One transaction a call over one connection, {runs[0]["transactions"]:,} transactions a run. '
            f'Median of {len(runs)} runs. No transaction was refused in any run.', ''] + lines
    open(os.path.join(run, 'README.md'), 'w').write('\n'.join(text) + '\n')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    main(sys.argv[1])

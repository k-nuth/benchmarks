#!/usr/bin/env python3
# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

"""Turn the raw files of one run into its table.

    python3 summarize.py <run directory>

Reads bchn-N.json and knuth-N.json, takes the median across the runs, and
writes README.md in the run directory.
"""
import glob
import json
import os
import statistics
import sys


def main(run):
    read = lambda node: [json.load(open(path)) for path in sorted(glob.glob(os.path.join(run, f'{node}-*.json')))]
    bchn, knuth = read('bchn'), read('knuth')
    if len(bchn) == 0 or len(bchn) != len(knuth):
        raise SystemExit(f'{len(bchn)} runs of BCHN and {len(knuth)} of Knuth: it takes the same number of each, and at least one')
    if len({r['transactions'] for r in bchn + knuth}) != 1 or bchn[0]['transactions'] == 0:
        raise SystemExit('the runs do not have the same number of transactions, or have none')
    if any(r['refused'] or r['connections'] != 1 for r in bchn + knuth):
        raise SystemExit('a run has refused transactions, or more than one connection')
    rate = lambda runs: statistics.median(r['accepted per second'] for r in runs)
    slowest = lambda runs: max(r['slowest call, ms'] for r in runs)
    b, k = rate(bchn), rate(knuth)
    text = [open(os.path.join(run, 'machine.md')).read().rstrip(), '',
            '## Transactions accepted through JSON-RPC', '',
            f'`sendrawtransaction`, one transaction a call over one connection, {bchn[0]["transactions"]:,} '
            f'transactions a run. Median of {len(bchn)} runs of each node. No transaction was refused in any run.', '',
            '| | BCHN 29.2.0 | Knuth 1.10.0 | Knuth is faster by |', '|---|---:|---:|---:|',
            f'| Accepted per second | {b:,.0f} | {k:,.0f} | {k / b:.1f}× |',
            f'| Time for each transaction | {1e6 / b:,.0f} µs | {1e6 / k:,.0f} µs | |',
            f'| Slowest call of the runs | {slowest(bchn):.0f} ms | {slowest(knuth):.0f} ms | |']
    open(os.path.join(run, 'README.md'), 'w').write('\n'.join(text) + '\n')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    main(sys.argv[1])

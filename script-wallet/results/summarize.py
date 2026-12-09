#!/usr/bin/env python3
# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

"""Turn the raw files of one run into its tables and charts.

    python3 summarize.py <run directory>

Reads knuth-native-N.tsv, libauth-rs-N.tsv, wasm-N.json and, when the run has
them, browser-<name>-N.json, takes the median across the runs of each figure,
and writes README.md, native.svg and wasm.svg in the run directory.
"""
import collections
import glob
import json
import os
import re
import statistics
import sys

SURFACE, TEXT, MUTED, GRID, BAR = '#ffffff', '#191919', '#666666', '#e4e4e4', '#257de0'


NOTES = collections.OrderedDict()


def note(side, operation, rules, reason):
    """A figure that is missing, and why the harness said it is."""
    NOTES.setdefault((side, operation, rules), reason)


def complete(run):
    """Stops unless the capture is whole: the same repetitions of each harness,
    and the same rows in every file of a harness."""
    def tsv_rows(path):
        return {tuple(parts[:2]) for parts in (line.split('\t') for line in open(path).read().splitlines()[1:])
                if len(parts) == 3}

    def wasm_rows(path):
        return {(result['operation'], section['settings'].get('rules', '-'), result['library'])
                for section in json.load(open(path))['sections'] for result in section['results']}

    kinds = [('knuth-native-*.tsv', tsv_rows), ('libauth-rs-*.tsv', tsv_rows), ('wasm-*.json', wasm_rows)]
    kinds += [(f'browser-{name}-*.json', wasm_rows) for name in sorted(
        {re.match(r'browser-(.+)-\d+\.json$', os.path.basename(path)).group(1)
         for path in glob.glob(os.path.join(run, 'browser-*-*.json'))})]
    repetitions = None
    for pattern, rows_of in kinds:
        paths = sorted(glob.glob(os.path.join(run, pattern)))
        numbers = sorted(int(re.search(r'-(\d+)\.\w+$', path).group(1)) for path in paths)
        if not paths:
            raise SystemExit(f'no {pattern} in {run}')
        if not pattern.startswith('browser-'):
            if repetitions is None:
                repetitions = numbers
            elif numbers != repetitions:
                raise SystemExit(f'{pattern} has repetitions {numbers}, the others {repetitions}: the capture is not whole')
        first = rows_of(paths[0])
        if not first:
            raise SystemExit(f'{paths[0]} has no measurement: the capture is not whole')
        for path in paths[1:]:
            if rows_of(path) != first:
                raise SystemExit(f'{path} does not have the rows of {paths[0]}: the capture is not whole')


def read_tsv(pattern, side):
    figures = collections.OrderedDict()
    for path in sorted(glob.glob(pattern)):
        for line in open(path).read().splitlines()[1:]:
            parts = line.split('\t')
            if len(parts) != 3:
                continue
            try:
                value = float(parts[2])
            except ValueError:
                # The harness did not time it and says why in place of the figure.
                value = None
                note(side, parts[0], parts[1], parts[2])
            figures.setdefault((parts[0], parts[1]), []).append(value)
    return collections.OrderedDict(
        (k, statistics.median(v) if all(x is not None for x in v) else None) for k, v in figures.items())


def read_wasm(pattern):
    figures = collections.OrderedDict()
    for path in sorted(glob.glob(pattern)):
        for section in json.load(open(path))['sections']:
            rules = section['settings'].get('rules', '-')
            for result in section['results']:
                key = (result['operation'], rules)
                if 'skipped' in result:
                    note({'knuth': 'Knuth', 'libauth': 'Libauth'}[result['library']], key[0], rules, result['skipped'])
                figures.setdefault(key, {}).setdefault(result['library'], []).append(result.get('nsMedian'))
    out = collections.OrderedDict()
    for key, by_library in figures.items():
        out[key] = {lib: (statistics.median(v) if all(x is not None for x in v) else None)
                    for lib, v in by_library.items()}
    return out


def read_browsers(run):
    """What each browser reported: its figures, what it calls itself, and the
    rounds too short for its clock."""
    names = sorted({re.match(r'browser-(.+)-\d+\.json$', os.path.basename(path)).group(1)
                    for path in glob.glob(os.path.join(run, 'browser-*-*.json'))})
    browsers = []
    for name in names:
        pattern = os.path.join(run, f'browser-{name}-*.json')
        reports = [json.load(open(path)) for path in sorted(glob.glob(pattern))]
        step = max(report['clockStepMs'] for report in reports)
        coarse = collections.OrderedDict()
        for report in reports:
            for section in report['sections']:
                rules = section['settings'].get('rules', '-')
                for result in section['results']:
                    if 'nsMedian' in result and result['nsMedian'] * result['items'] / 1e6 < 50 * step:
                        coarse.setdefault((result['operation'], rules, result['library']), None)
        browsers.append({'name': name.capitalize(), 'agent': reports[0]['environment'], 'step': step,
                         'load': statistics.median(report['knuthLoadMs'] for report in reports),
                         'figures': read_wasm(pattern), 'coarse': list(coarse)})
    return browsers


def browser_section(browser, rows):
    coarse = ''
    if browser['coarse']:
        listed = '\n'.join(f"- {operation} ({rules} rules), {'Knuth' if library == 'knuth' else 'Libauth'}"
                           for operation, rules, library in browser['coarse'])
        coarse = (f"\nA timed round of these lasted under fifty steps of that clock, so each of their figures "
                  f"can be off by up to a few percent:\n\n{listed}\n")
    return f"""## WebAssembly in {browser['name']}: Knuth against Libauth

`{browser['agent']}`

The page was cross-origin isolated; its clock moved in steps of {browser['step'] * 1000:.0f} µs. Loading and
instantiating the Knuth module took {browser['load']:.0f} ms (median).
{coarse}
{table(rows, 'Libauth')}

"""


def microseconds(ns):
    return 'not timed' if ns is None else f'{ns / 1000:.1f}'


def times(ratio):
    return '' if ratio is None else f'{ratio:.1f}×'


def table(rows, other):
    lines = [f'| Operation | Rules | Knuth (µs) | {other} (µs) | Knuth is faster by |',
             '|---|---|---:|---:|---:|']
    for operation, rules, knuth, theirs in rows:
        ratio = theirs / knuth if knuth and theirs else None
        lines.append(f'| {operation} | {rules} | {microseconds(knuth)} | {microseconds(theirs)} | {times(ratio)} |')
    return '\n'.join(lines)


def chart(path, title, rows, other):
    """Horizontal bars: how many times faster Knuth is, one bar per operation."""
    rows = [(op, rules, theirs / knuth) for op, rules, knuth, theirs in rows if knuth and theirs]
    label_w, plot_w, row_h, bar_h, top = 470, 380, 24, 14, 56
    upper = max(5, int(max(r[2] for r in rows)) + 1)
    height = top + row_h * len(rows) + 36
    width = label_w + plot_w + 70
    x = lambda v: label_w + plot_w * v / upper
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
           f'viewBox="0 0 {width} {height}" font-family="-apple-system,Segoe UI,Helvetica,Arial,sans-serif" '
           f'role="img" aria-label="{title}">',
           f'<rect width="{width}" height="{height}" fill="{SURFACE}"/>',
           f'<text x="16" y="24" font-size="15" font-weight="600" fill="{TEXT}">{title}</text>',
           f'<text x="16" y="42" font-size="12" fill="{MUTED}">Time of {other} divided by time of Knuth, '
           f'same inputs. The line at 1× is equal speed. Debugging is in the tables.</text>']
    for tick in range(0, upper + 1):
        strong = tick == 1
        out.append(f'<line x1="{x(tick):.1f}" y1="{top - 4}" x2="{x(tick):.1f}" y2="{top + row_h * len(rows)}" '
                   f'stroke="{MUTED if strong else GRID}" stroke-width="1"'
                   + (' stroke-dasharray="3 3"' if strong else '') + '/>')
        out.append(f'<text x="{x(tick):.1f}" y="{top + row_h * len(rows) + 16}" font-size="11" '
                   f'text-anchor="middle" fill="{MUTED}">{tick}×</text>')
    for i, (operation, rules, ratio) in enumerate(rows):
        y = top + row_h * i + (row_h - bar_h) / 2
        if len(operation) > 58:
            operation = operation[:57] + '…'
        label = operation if rules == '-' else f'{operation} ({rules})'
        w = x(ratio) - label_w
        out.append(f'<text x="{label_w - 8}" y="{y + bar_h - 3}" font-size="12" text-anchor="end" '
                   f'fill="{TEXT}">{label.replace("&", "&amp;")}</text>')
        out.append(f'<path d="M{label_w},{y} h{w - 4:.1f} a4,4 0 0 1 4,4 v{bar_h - 8} a4,4 0 0 1 -4,4 '
                   f'h{-(w - 4):.1f} z" fill="{BAR}"><title>{label}: {ratio:.2f}×</title></path>')
        out.append(f'<text x="{x(ratio) + 6:.1f}" y="{y + bar_h - 3}" font-size="12" fill="{TEXT}">{ratio:.1f}×</text>')
    out.append('</svg>')
    open(path, 'w').write('\n'.join(out) + '\n')


def short(operation):
    return operation.split(': ', 1)[1] if ': ' in operation else operation


def main(run):
    described = os.path.join(run, 'machine.md')
    if not os.path.exists(described):
        raise SystemExit(f'{described} is missing: the machine and the versions of the run, as results/README.md says')
    machine = open(described).read().split('\n', 1)[1].strip()
    complete(run)
    knuth = read_tsv(os.path.join(run, 'knuth-native-*.tsv'), 'Knuth')
    rs = read_tsv(os.path.join(run, 'libauth-rs-*.tsv'), 'libauth-rs')
    wasm = read_wasm(os.path.join(run, 'wasm-*.json'))

    native_rows = [(op, rules, ns, rs.get((op, rules))) for (op, rules), ns in knuth.items()]
    wasm_rows = [(op, rules, v.get('knuth'), v.get('libauth')) for (op, rules), v in wasm.items()]

    def evaluated(rows):
        return [(short(op), rules, a, b) for op, rules, a, b in rows if not op.startswith('debug: ')]

    chart(os.path.join(run, 'native.svg'), 'Native: Knuth against libauth-rs', evaluated(native_rows), 'libauth-rs')
    chart(os.path.join(run, 'wasm.svg'), 'WebAssembly: Knuth against Libauth', evaluated(wasm_rows), 'Libauth')

    def spread(rows):
        ratios = [b / a for _, _, a, b in rows if a and b]
        return min(ratios), statistics.median(ratios), max(ratios)

    n_lo, n_mid, n_hi = spread(native_rows)
    w_lo, w_mid, w_hi = spread(wasm_rows)
    browser_lines, browser_sections = '', ''
    for browser in read_browsers(run):
        rows = [(op, rules, v.get('knuth'), v.get('libauth')) for (op, rules), v in browser['figures'].items()]
        lo, mid, hi = spread(rows)
        browser_lines += (f"| WebAssembly in {browser['name']}, against Libauth | "
                          f"{sum(1 for r in rows if r[2] and r[3])} | {lo:.1f}×, {mid:.1f}×, {hi:.1f}× |\n")
        browser_sections += browser_section(browser, rows)
    notes = '\n'.join(f'- {operation} ({rules} rules): {side} {reason}.'
                      for (side, operation, rules), reason in NOTES.items())
    if notes:
        notes = ('## Not timed\n\nBefore timing, each harness checks that the library accepts every input. These were '
                 'not timed, for the reason the harness recorded. The record says which library gave the answer, not '
                 'which answer is right.\n\n' + notes + '\n\n')
    text = f'''# Script and wallet operations: {os.path.basename(os.path.normpath(run))}

Generated by [`summarize.py`](../summarize.py) from the raw files in this directory. Every time is the
median across the runs, in microseconds per operation; lower is faster. Each "faster by" divides those two medians, the
other's by Knuth's. The table below has the least, the middle and the most of those ratios over the operations.

| | Operations compared | Knuth is faster by (least, median, most) |
|---|---:|---|
| Native, against libauth-rs | {sum(1 for r in native_rows if r[2] and r[3])} | {n_lo:.1f}×, {n_mid:.1f}×, {n_hi:.1f}× |
| WebAssembly in Node.js, against Libauth | {sum(1 for r in wasm_rows if r[2] and r[3])} | {w_lo:.1f}×, {w_mid:.1f}×, {w_hi:.1f}× |
{browser_lines}
## Machine and versions

{machine}

## Native: Knuth against libauth-rs

The chart has the operations that verify or evaluate; debugging is in the table.

![Native: Knuth against libauth-rs](native.svg)

{table(native_rows, 'libauth-rs')}

## WebAssembly in Node.js: Knuth against Libauth

The chart has the operations that verify or evaluate; debugging is in the table.

![WebAssembly: Knuth against Libauth](wasm.svg)

{table(wasm_rows, 'Libauth')}

{browser_sections}{notes}## Raw files

`knuth-native-N.tsv`, `libauth-rs-N.tsv`, `wasm-N.json` and `browser-<name>-N.json` are the unmodified output of
run N of each harness.
'''
    open(os.path.join(run, 'README.md'), 'w').write(text)


if __name__ == '__main__':
    main(sys.argv[1])

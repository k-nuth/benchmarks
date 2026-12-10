// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// Loaded by browser.html, which serve.mjs serves. Runs the shared benchmark
// with the published Knuth bundle and libauth, both as a page would load them,
// shows the tables and posts the report back to the server.

import * as libauth from '@bitauth/libauth';

import { formatResults, runBenchmarks } from './bench.mjs';
import { runVmBenchmarks } from './vm-bench.mjs';

const log = document.getElementById('log');
const say = (text) => { log.textContent += `\n${text}`; };
// Lets the page paint between sections.
const pause = () => new Promise((resolve) => setTimeout(resolve, 50));

// The smallest step the page's clock takes: browsers round it, and a round of
// a benchmark that lasts only a few steps is not a measurement.
const clockStepMs = () => {
    let smallest = Infinity;
    for (let i = 0; i < 200; ++i) {
        const start = performance.now();
        let next = performance.now();
        while (next === start) next = performance.now();
        smallest = Math.min(smallest, next - start);
    }
    return smallest;
};

const version = async (specifier) => {
    try {
        return (await (await fetch(`node_modules/${specifier}/package.json`)).json()).version;
    } catch {
        return 'unknown version';
    }
};

const main = async () => {
    const kth = globalThis.__KTH_MODULE__;
    const base = new URL('node_modules/@knuth/js-wasm/src/', location.href);
    const loadStart = performance.now();
    await kth.loadLib(new URL('kth.wasm', base).href, new URL('kth.js', base).href);
    const knuthLoadMs = performance.now() - loadStart;

    const libauthNext = await import('libauth-next').catch(() => undefined);
    const now = () => performance.now();
    const sections = [];
    const add = async (title, run) => {
        say(`running: ${title}`);
        await pause();
        const section = { title, ...run() };
        sections.push(section);
        say(`\n${title}\nmedian of ${section.settings.rounds} rounds, after one untimed round\n\n${formatResults(section)}`);
    };

    await add(`Knuth JS-WASM ${await version('@knuth/js-wasm')} against libauth ${await version('@bitauth/libauth')}`,
        () => runBenchmarks({ kth, libauth, now }));
    await add(`Script virtual machine, 2023 rules, against libauth ${await version('@bitauth/libauth')}`,
        () => runVmBenchmarks({ kth, libauth, rules: '2023', now }));
    if (libauthNext !== undefined) {
        await add(`Script virtual machine, 2026 rules, against libauth ${await version('libauth-next')}`,
            () => runVmBenchmarks({ kth, libauth: libauthNext, rules: '2026', now }));
    }

    const report = {
        environment: navigator.userAgent,
        crossOriginIsolated: globalThis.crossOriginIsolated === true,
        clockStepMs: clockStepMs(),
        knuthLoadMs,
        sections,
    };
    const body = JSON.stringify(report, (key, value) => (typeof value === 'bigint' ? value.toString() : value), 2);
    await fetch(`/result${location.search}`, { method: 'POST', body });
    say('\nreport posted');
    document.title = 'done';
};

main().catch((error) => {
    say(`\nfailed: ${error?.stack ?? error}`);
    document.title = 'failed';
});

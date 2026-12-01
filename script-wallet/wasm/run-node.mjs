// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// node run-node.mjs [--json]
//
// Loads the bundle and the WebAssembly module this repository ships (bin/),
// and libauth from node_modules, and runs the shared benchmark.

import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import process from 'node:process';

import * as libauth from '@bitauth/libauth';

import { formatResults, runBenchmarks } from './bench.mjs';
import { runVmBenchmarks } from './vm-bench.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
// The published package: its bundle and its WebAssembly module.
const knuth = path.join(here, 'node_modules/@knuth/js-wasm');

// Constants webpack defines for a build of the sources; the shipped bundle
// reads them as globals when it is loaded outside that build.
globalThis.SENSITIVE_LOGS_ENABLED = false;
globalThis.LOCAL_ELECTRUM_ENABLED = false;

const require = createRequire(import.meta.url);
const kth = require(path.join(knuth, 'src/kth.js'));
await kth.loadLib(path.join(knuth, 'src/kth.wasm'), path.join(knuth, 'src/kth.js'));

const now = () => performance.now();
const packageVersion = (specifier) => {
    try {
        return require(`${specifier}/package.json`).version;
    } catch {
        return 'unknown version';
    }
};

// libauth's prerelease line, when it is installed under this name: the only
// one with the rules of the 2025 and 2026 upgrades.
//   npm install --no-save libauth-next@npm:@bitauth/libauth@next
const libauthNext = await import('libauth-next').catch(() => undefined);

const sections = [{
    title: `Knuth JS-WASM ${require(path.join(knuth, 'package.json')).version} against libauth ${packageVersion('@bitauth/libauth')}`,
    ...runBenchmarks({ kth, libauth, now }),
}, {
    title: `Script virtual machine, 2023 rules, against libauth ${packageVersion('@bitauth/libauth')}`,
    ...runVmBenchmarks({ kth, libauth, rules: '2023', now }),
}];
if (libauthNext !== undefined) {
    sections.push({
        title: `Script virtual machine, 2026 rules, against libauth ${packageVersion('libauth-next')}`,
        ...runVmBenchmarks({ kth, libauth: libauthNext, rules: '2026', now }),
    });
}

const report = { environment: `node ${process.version} (${process.platform} ${process.arch})`, sections };
if (process.argv.includes('--json')) {
    console.log(JSON.stringify(report, (key, value) => (typeof value === 'bigint' ? value.toString() : value), 2));
} else {
    console.log(report.environment);
    for (const section of sections) {
        console.log(`\n${section.title}\nmedian of ${section.settings.rounds} rounds, after one untimed round\n`);
        console.log(formatResults(section));
    }
    if (libauthNext === undefined) {
        console.log('\nlibauth-next is not installed: the 2026 rules were not compared.');
    }
}

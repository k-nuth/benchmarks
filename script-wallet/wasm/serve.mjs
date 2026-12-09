// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// node serve.mjs <output directory> [port]
//
// Serves this directory to a browser on this machine and stores what the page
// reports. Open the address it prints, with a name for the browser:
//
//   http://localhost:8377/browser.html?label=chrome
//
// The page runs the shared benchmark and posts its report, which is written
// as browser-<label>-N.json in the output directory. The responses carry the
// headers that make the page cross-origin isolated, which is what gives it
// the finest clock a browser offers.

import { createServer } from 'node:http';
import { existsSync, mkdirSync, readFileSync, statSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';
import process from 'node:process';

const here = path.dirname(fileURLToPath(import.meta.url));
const out = process.argv[2];
const port = Number(process.argv[3] ?? 8377);
if (out === undefined) {
    console.error('usage: node serve.mjs <output directory> [port]');
    process.exit(2);
}
mkdirSync(out, { recursive: true });

const types = {
    '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.mjs': 'text/javascript',
    '.wasm': 'application/wasm', '.json': 'application/json',
};
const isolation = {
    'Cross-Origin-Opener-Policy': 'same-origin',
    'Cross-Origin-Embedder-Policy': 'require-corp',
    'Cache-Control': 'no-store',
};

const store = (label, body) => {
    for (let n = 1; ; ++n) {
        const file = path.join(out, `browser-${label}-${n}.json`);
        if (existsSync(file)) continue;
        writeFileSync(file, body);
        return file;
    }
};

createServer((request, response) => {
    let url;
    try {
        url = new URL(request.url, 'http://localhost');
    } catch {
        response.writeHead(400, isolation).end('bad request');
        return;
    }
    if (request.method === 'POST' && url.pathname === '/result') {
        const label = (url.searchParams.get('label') ?? 'browser').replace(/[^a-z0-9.]/gi, '');
        const chunks = [];
        request.on('data', (chunk) => chunks.push(chunk));
        request.on('end', () => {
            console.log(`wrote ${store(label === '' ? 'browser' : label, Buffer.concat(chunks))}`);
            response.writeHead(204, isolation).end();
        });
        return;
    }
    let name;
    try {
        name = decodeURIComponent(url.pathname);
    } catch {
        response.writeHead(400, isolation).end('bad path');
        return;
    }
    const file = path.join(here, path.normalize(name));
    if ( ! file.startsWith(here + path.sep) || ! existsSync(file) || ! statSync(file).isFile()) {
        response.writeHead(404, isolation).end('not found');
        return;
    }
    response.writeHead(200, { ...isolation, 'Content-Type': types[path.extname(file)] ?? 'application/octet-stream' });
    response.end(readFileSync(file));
}).listen(port, '127.0.0.1', () => console.log(`http://localhost:${port}/browser.html?label=browser`));

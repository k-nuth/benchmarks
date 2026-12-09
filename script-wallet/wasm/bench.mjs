// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// Knuth's bindings and libauth doing the same two jobs on the same input,
// through the API an application would call:
//
//   - verifying a signed P2PKH spend (ECDSA and Schnorr), script and all;
//   - turning a wallet seed into the first address of an account.
//
// Environment-agnostic on purpose: it is handed the two libraries already
// loaded, and a clock, so node and a browser page run this same file.
//
// Each case is checked before it is timed. Both libraries have to accept every
// valid spend, refuse a damaged one, and produce the same address from the same
// seed: a benchmark of two things that do not agree measures nothing.

import { createSpends, createWalletSeeds } from './fixtures.mjs';

export const defaults = {
    spends: 512,
    wallets: 256,
    rounds: 7,
    derivationPath: "m/44'/145'/0'/0",
};

const median = (values) => {
    const sorted = [...values].sort((a, b) => a - b);
    const middle = sorted.length >> 1;
    return sorted.length % 2 === 1 ? sorted[middle] : (sorted[middle - 1] + sorted[middle]) / 2;
};

// Each entry of `runs` does the whole batch once with one library. One untimed
// round of each first, so neither side is charged for its first call; then
// `rounds` timed ones. In every round both libraries run, one after the other,
// and the one that goes first changes from round to round, so that neither is
// always measured on the state the other left.
export const timeAlternated = (runs, items, rounds, now) => {
    const libraries = Object.keys(runs);
    for (const library of libraries) runs[library]();
    const perItem = Object.fromEntries(libraries.map((library) => [library, []]));
    const order = [];
    for (let round = 0; round < rounds; ++round) {
        const sequence = round % 2 === 0 ? libraries : [...libraries].reverse();
        order.push(sequence[0]);
        for (const library of sequence) {
            const start = now();
            runs[library]();
            perItem[library].push(((now() - start) * 1e6) / items);
        }
    }
    return Object.fromEntries(libraries.map((library) => [library, {
        nsMedian: median(perItem[library]), nsBest: Math.min(...perItem[library]), rounds, firstInRound: order,
    }]));
};

const damaged = (spend) => {
    // A bit of the signature, inside the first push of the unlocking bytecode.
    // Version (4) + input count (1) + outpoint (36) + script length (1) + push
    // opcode (1) puts byte 60 well inside the signature of either scheme.
    const encoded = Uint8Array.from(spend.encoded);
    encoded[60] ^= 0x01;
    return { ...spend, encoded };
};

const knuthVerifier = (kth) => {
    const flags = BigInt(kth.ScriptFlags.allRules);
    // Parsing is part of the job for both: each is handed encoded bytes.
    return (spend) => {
        const transaction = kth.Transaction.fromData(spend.encoded);
        const prevout = kth.Script.fromData(spend.lockingBytecode, false);
        return kth.Script.verify(
            transaction, 0, flags, transaction.inputs[0].script, prevout, spend.valueSatoshis) === 0;
    };
};

const libauthVerifier = (libauth) => {
    const vm = libauth.createVirtualMachineBCH();
    return (spend) => {
        const transaction = libauth.decodeTransactionBCH(spend.encoded);
        if (typeof transaction === 'string') {
            return false;
        }
        return vm.verify({
            sourceOutputs: [{ lockingBytecode: spend.lockingBytecode, valueSatoshis: spend.valueSatoshis }],
            transaction,
        }) === true;
    };
};

const knuthAddress = (kth, path) => (seed) => {
    const wallet = new kth.Wallet(seed, path, 'MAINNET');
    try {
        return wallet.getAddress(0).encodedCashAddr();
    } finally {
        wallet.dispose();
    }
};

const libauthAddress = (libauth, path) => (seed) => {
    const master = libauth.deriveHdPrivateNodeFromSeed(seed);
    const child = libauth.deriveHdPath(master, `${path}/0`);
    if (typeof child === 'string') {
        throw new Error(child);
    }
    const publicKey = libauth.secp256k1.derivePublicKeyCompressed(child.privateKey);
    if (typeof publicKey === 'string') {
        throw new Error(publicKey);
    }
    const encoded = libauth.publicKeyToP2pkhCashAddress({ publicKey });
    if (typeof encoded === 'string') {
        throw new Error(encoded);
    }
    return encoded.address;
};

const requireAgreement = (name, spends, knuth, libauth) => {
    for (const [index, spend] of spends.entries()) {
        if ( ! knuth(spend)) throw new Error(`${name}: Knuth refused valid spend ${index}`);
        if ( ! libauth(spend)) throw new Error(`${name}: libauth refused valid spend ${index}`);
    }
    const bad = damaged(spends[0]);
    if (knuth(bad)) throw new Error(`${name}: Knuth accepted a damaged signature`);
    if (libauth(bad)) throw new Error(`${name}: libauth accepted a damaged signature`);
};

/**
 * @param {{ kth: object, libauth: object, now: () => number, options?: Partial<typeof defaults> }} context
 *        `now` returns milliseconds, with sub-millisecond resolution.
 */
export const runBenchmarks = ({ kth, libauth, now, options = {} }) => {
    const settings = { ...defaults, ...options };
    const results = [];

    const verifiers = { knuth: knuthVerifier(kth), libauth: libauthVerifier(libauth) };
    for (const scheme of ['ecdsa', 'schnorr']) {
        const spends = createSpends(settings.spends, scheme, scheme === 'ecdsa' ? 101 : 202);
        requireAgreement(scheme, spends, verifiers.knuth, verifiers.libauth);
        const runs = Object.fromEntries(Object.entries(verifiers).map(([library, verify]) => [library, () => {
            for (const spend of spends) {
                if ( ! verify(spend)) throw new Error(`${library} refused a valid ${scheme} spend while timed`);
            }
        }]));
        for (const [library, timing] of Object.entries(timeAlternated(runs, spends.length, settings.rounds, now))) {
            results.push({ operation: `verify P2PKH spend (${scheme})`, library, items: spends.length, ...timing });
        }
    }

    const seeds = createWalletSeeds(settings.wallets, 303);
    const derive = {
        knuth: knuthAddress(kth, settings.derivationPath),
        libauth: libauthAddress(libauth, settings.derivationPath),
    };
    for (const [index, seed] of seeds.entries()) {
        const ours = derive.knuth(seed);
        const theirs = derive.libauth(seed);
        if (ours !== theirs) {
            throw new Error(`wallet ${index}: Knuth derived ${ours}, libauth ${theirs}`);
        }
    }
    const runs = Object.fromEntries(Object.entries(derive).map(([library, address]) => [library, () => {
        for (const seed of seeds) {
            address(seed);
        }
    }]));
    for (const [library, timing] of Object.entries(timeAlternated(runs, seeds.length, settings.rounds, now))) {
        results.push({ operation: 'wallet seed to first address', library, items: seeds.length, ...timing });
    }

    return { settings, results };
};

/** A plain-text table: one line per operation, Knuth against libauth. */
export const formatResults = ({ results }) => {
    const operations = [...new Set(results.map((r) => r.operation))];
    const width = Math.max(32, ...operations.map((operation) => operation.length));
    const lines = [`${'operation'.padEnd(width)} ${'Knuth ns/op'.padStart(13)} ${'libauth ns/op'.padStart(15)}   Knuth vs libauth`];
    const cell = (row, size) => (row === undefined || row.skipped !== undefined ? '-' : row.nsMedian.toFixed(0)).padStart(size);
    for (const operation of operations) {
        const of = (library) => results.find((r) => r.operation === operation && r.library === library);
        const knuth = of('knuth');
        const other = of('libauth');
        const skipped = [['Knuth', knuth], ['libauth', other]]
            .filter(([, row]) => row?.skipped !== undefined).map(([name, row]) => `${name} ${row.skipped}`);
        let verdict = skipped.join('; ');
        if (skipped.length === 0) {
            const ratio = other.nsMedian / knuth.nsMedian;
            verdict = ratio >= 1 ? `${ratio.toFixed(2)}x faster` : `${(1 / ratio).toFixed(2)}x slower`;
        }
        lines.push(`${operation.padEnd(width)} ${cell(knuth, 13)} ${cell(other, 15)}   ${verdict}`);
    }
    return lines.join('\n');
};

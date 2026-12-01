// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// Script workloads for the virtual machine benchmarks: one transaction per
// workload, spending one output whose locking bytecode is the script under
// test. Built with libauth only, outside any timed region.
//
// Every script leaves exactly one true item, pushes minimally and uses only
// pushes to unlock, so it is valid under consensus rules in both libraries.
// The `rules` of a workload name the oldest rule set it runs under: "2023"
// scripts stay inside the limits of that upgrade (201 counted operations,
// 520-byte items, 8-byte numbers); "2025" ones need the limits and the
// arbitrary-precision numbers of the 2025 upgrade.

import {
    encodeDataPush, encodeTransactionBCH, generateSigningSerializationBCH, hash256, secp256k1, sha256,
} from '@bitauth/libauth';

import { createRandom } from './fixtures.mjs';

const op = Object.freeze({
    _0: 0x00, _1: 0x51, _2: 0x52, _3: 0x53, _7: 0x57,
    toAltStack: 0x6b, fromAltStack: 0x6c, drop2: 0x6d, dup2: 0x6e, dup3: 0x6f,
    drop: 0x75, dup: 0x76, nip: 0x77, over: 0x78, rot: 0x7b, swap: 0x7c,
    cat: 0x7e, split: 0x7f, size: 0x82, equal: 0x87,
    sub: 0x94, mul: 0x95, div: 0x96, mod: 0x97, numEqual: 0x9c,
    sha256: 0xa8, hash160: 0xa9, hash256: 0xaa, checkSig: 0xac, checkMultiSig: 0xae,
    checkDataSigVerify: 0xbb, reverseBytes: 0xbc,
    inputIndex: 0xc0, txVersion: 0xc2, utxoValue: 0xc6, outputBytecode: 0xcd,
});

const sighashType = 0x41;
const spentSatoshis = 100_000n;

const concat = (...parts) => Uint8Array.from(parts.flatMap((part) => (typeof part === 'number' ? [part] : [...part])));
const repeat = (count, ...parts) => concat(...Array.from({ length: count }, () => concat(...parts)));
const push = (data) => encodeDataPush(data);

const privateKey = (random) => {
    for (;;) {
        const candidate = random.bytes(32);
        if (secp256k1.validatePrivateKey(candidate)) return candidate;
    }
};

// A positive script number of exactly `length` bytes, minimally encoded.
const positiveNumber = (random, length) => {
    const bytes = random.bytes(length);
    bytes[length - 1] = (bytes[length - 1] & 0x7f) | 0x01;
    return bytes;
};

/**
 * @param lockingBytecode the script under test
 * @param unlock unlocking bytecode, or a function of the signing digest for
 *        workloads that sign the transaction
 */
const spend = (random, lockingBytecode, unlock) => {
    const sourceOutputs = [{ lockingBytecode, valueSatoshis: spentSatoshis }];
    const transaction = {
        version: 2,
        locktime: 0,
        inputs: [{
            outpointIndex: 0,
            outpointTransactionHash: random.bytes(32),
            sequenceNumber: 0xFFFFFFFE,
            unlockingBytecode: new Uint8Array(0),
        }],
        outputs: [{
            lockingBytecode: concat(op.dup, op.hash160, push(random.bytes(20)), 0x88, op.checkSig),
            valueSatoshis: spentSatoshis - 1_000n,
        }],
    };
    if (typeof unlock === 'function') {
        const preimage = generateSigningSerializationBCH(
            { inputIndex: 0, sourceOutputs, transaction },
            { coveredBytecode: lockingBytecode, signingSerializationType: Uint8Array.of(sighashType) });
        transaction.inputs[0].unlockingBytecode = unlock(hash256(preimage));
    } else {
        transaction.inputs[0].unlockingBytecode = unlock;
    }
    return { encoded: encodeTransactionBCH(transaction), lockingBytecode, valueSatoshis: spentSatoshis };
};

const signed = (sign, key, digest) => {
    const signature = sign(key, digest);
    if (typeof signature === 'string') throw new Error(signature);
    return push(concat(signature, sighashType));
};

const workloads = [
    {
        name: 'arithmetic: 38 x (dup, 2 mul, swap, sub)',
        rules: '2023',
        build: (random) => spend(random,
            concat(repeat(38, op.dup, op._2, op.mul, op.swap, op.sub), op._7, op.numEqual),
            Uint8Array.of(op._7)),
    },
    {
        name: 'hashing: SHA-256 chained 198 times',
        rules: '2023',
        build: (random) => spend(random,
            concat(repeat(198, op.sha256), op.size, op.nip),
            push(random.bytes(32))),
    },
    {
        name: 'hashing: HASH256 of a 520-byte item, 65 times',
        rules: '2023',
        build: (random) => spend(random,
            concat(repeat(65, op.dup, op.hash256, op.drop), op.size, op.nip),
            push(random.bytes(520))),
    },
    {
        name: 'stack: 49 x (rot, toalt, fromalt, swap)',
        rules: '2023',
        build: (random) => spend(random,
            concat(repeat(49, op.rot, op.toAltStack, op.fromAltStack, op.swap), op.drop2),
            Uint8Array.of(op._1, op._2, op._3)),
    },
    {
        name: 'bytes: 39 x (dup cat, split, drop, reverse) on 200 bytes',
        rules: '2023',
        build: (random) => spend(random,
            concat(repeat(39, op.dup, op.cat, push(Uint8Array.of(200, 0)), op.split, op.drop, op.reverseBytes),
                op.size, op.nip),
            push(random.bytes(200))),
    },
    {
        name: 'introspection: 28 x (utxo value, output bytecode, version)',
        rules: '2023',
        build: (random) => spend(random,
            concat(repeat(28, op.inputIndex, op.utxoValue, op.drop, op._0, op.outputBytecode, op.drop,
                op.txVersion, op.drop), op._1),
            new Uint8Array(0)),
    },
    {
        name: 'signatures: pay to public key (Schnorr)',
        rules: '2023',
        build: (random) => {
            const key = privateKey(random);
            return spend(random,
                concat(push(secp256k1.derivePublicKeyCompressed(key)), op.checkSig),
                (digest) => signed(secp256k1.signMessageHashSchnorr, key, digest));
        },
    },
    {
        name: 'signatures: CHECKDATASIG (Schnorr), 3 times',
        rules: '2023',
        build: (random) => {
            const key = privateKey(random);
            const message = random.bytes(32);
            const signature = secp256k1.signMessageHashSchnorr(key, sha256.hash(message));
            return spend(random,
                concat(repeat(3, op.dup3, op.checkDataSigVerify), op.drop2, op.drop, op._1),
                concat(push(signature), push(message), push(secp256k1.derivePublicKeyCompressed(key))));
        },
    },
    {
        name: 'signatures: 2-of-3 multisig (ECDSA)',
        rules: '2023',
        build: (random) => {
            const keys = [privateKey(random), privateKey(random), privateKey(random)];
            const locking = concat(op._2, ...keys.map((k) => push(secp256k1.derivePublicKeyCompressed(k))),
                op._3, op.checkMultiSig);
            return spend(random, locking, (digest) => concat(op._0,
                signed(secp256k1.signMessageHashDER, keys[0], digest),
                signed(secp256k1.signMessageHashDER, keys[1], digest)));
        },
    },
    {
        name: 'signatures: 2-of-3 multisig (Schnorr)',
        rules: '2023',
        build: (random) => {
            const keys = [privateKey(random), privateKey(random), privateKey(random)];
            const locking = concat(op._2, ...keys.map((k) => push(secp256k1.derivePublicKeyCompressed(k))),
                op._3, op.checkMultiSig);
            // The dummy is the bit field of the keys that signed: the first two.
            return spend(random, locking, (digest) => concat(op._3,
                signed(secp256k1.signMessageHashSchnorr, keys[0], digest),
                signed(secp256k1.signMessageHashSchnorr, keys[1], digest)));
        },
    },
    {
        name: 'big numbers: 256-byte x 256-byte multiply, 60 times',
        rules: '2025',
        build: (random) => spend(random,
            concat(repeat(60, op.dup2, op.mul, op.drop), op.drop2, op.size, op.nip),
            // The first push only buys operation budget, which grows with the
            // length of the unlocking bytecode.
            concat(push(random.bytes(8000)), push(positiveNumber(random, 256)), push(positiveNumber(random, 256)))),
    },
    {
        name: 'big numbers: 512-byte / 256-byte divide and modulo, 20 times',
        rules: '2025',
        build: (random) => spend(random,
            concat(repeat(20, op.dup2, op.div, op.drop, op.dup2, op.mod, op.drop), op.drop2, op.size, op.nip),
            concat(push(random.bytes(8000)), push(positiveNumber(random, 512)), push(positiveNumber(random, 256)))),
    },
];

/** `count` spends of each workload, from one seed. */
export const createVmWorkloads = (count, seed) => workloads.map((workload, index) => {
    const random = createRandom(seed + index);
    return {
        name: workload.name,
        rules: workload.rules,
        spends: Array.from({ length: count }, () => workload.build(random)),
    };
});

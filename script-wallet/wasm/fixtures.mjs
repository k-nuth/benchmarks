// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// What both libraries are given to work on. Built once, outside any timed
// region, and built with libauth alone so neither side is measured producing
// its own input.

import {
    encodeDataPush,
    encodeLockingBytecodeP2pkh,
    encodeTransactionBCH,
    generateSigningSerializationBCH,
    hash160,
    hash256,
    secp256k1,
} from '@bitauth/libauth';

// A small deterministic generator (xorshift128+ over BigInt), so a run can be
// repeated and the two libraries can be handed the very same bytes in node and
// in a browser. Not for keys anyone will use.
export const createRandom = (seed) => {
    const mask = (1n << 64n) - 1n;
    let a = BigInt.asUintN(64, BigInt(seed) * 0x9E3779B97F4A7C15n + 1n);
    let b = BigInt.asUintN(64, a ^ 0xD1B54A32D192ED03n) || 1n;
    const next = () => {
        let x = a;
        const y = b;
        a = y;
        x ^= (x << 23n) & mask;
        x ^= x >> 17n;
        x ^= y ^ (y >> 26n);
        b = x;
        return (x + y) & mask;
    };
    return {
        bytes: (length) => {
            const out = new Uint8Array(length);
            for (let i = 0; i < length; i += 8) {
                let word = next();
                for (let j = 0; j < 8 && i + j < length; ++j) {
                    out[i + j] = Number(word & 0xFFn);
                    word >>= 8n;
                }
            }
            return out;
        },
    };
};

const privateKey = (random) => {
    for (;;) {
        const candidate = random.bytes(32);
        if (secp256k1.validatePrivateKey(candidate)) {
            return candidate;
        }
    }
};

// SIGHASH_ALL | SIGHASH_FORKID.
const sighashType = 0x41;
const spentSatoshis = 100_000n;

/**
 * One signed transaction spending one P2PKH output, with everything a verifier
 * needs: the encoded transaction, and the locking bytecode and value of the
 * output it spends.
 *
 * @param {'ecdsa' | 'schnorr'} scheme
 */
export const createSpend = (random, scheme) => {
    const key = privateKey(random);
    const publicKey = secp256k1.derivePublicKeyCompressed(key);
    if (typeof publicKey === 'string') {
        throw new Error(publicKey);
    }
    const lockingBytecode = encodeLockingBytecodeP2pkh(hash160(publicKey));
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
            lockingBytecode: encodeLockingBytecodeP2pkh(random.bytes(20)),
            valueSatoshis: spentSatoshis - 1_000n,
        }],
    };

    const preimage = generateSigningSerializationBCH(
        { inputIndex: 0, sourceOutputs, transaction },
        { coveredBytecode: lockingBytecode, signingSerializationType: Uint8Array.of(sighashType) });
    const digest = hash256(preimage);
    const signature = scheme === 'schnorr'
        ? secp256k1.signMessageHashSchnorr(key, digest)
        : secp256k1.signMessageHashDER(key, digest);
    if (typeof signature === 'string') {
        throw new Error(signature);
    }

    transaction.inputs[0].unlockingBytecode = Uint8Array.of(
        ...encodeDataPush(Uint8Array.of(...signature, sighashType)),
        ...encodeDataPush(publicKey));

    return {
        scheme,
        encoded: encodeTransactionBCH(transaction),
        lockingBytecode,
        valueSatoshis: spentSatoshis,
    };
};

/** `count` spends of one scheme, from one seed. */
export const createSpends = (count, scheme, seed) => {
    const random = createRandom(seed);
    return Array.from({ length: count }, () => createSpend(random, scheme));
};

/** `count` 64-byte wallet seeds, from one seed. */
export const createWalletSeeds = (count, seed) => {
    const random = createRandom(seed);
    return Array.from({ length: count }, () => random.bytes(64));
};

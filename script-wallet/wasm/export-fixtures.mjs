// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// node export-fixtures.mjs > ../fixtures.tsv
//
// The benchmark's inputs as text, for harnesses that are not JavaScript: the
// same spends, seeds and script workloads the node runner builds, so another
// implementation can be measured on exactly the same work.
//
//   spend <TAB> <group> <TAB> <rules> <TAB> <transaction hex> <TAB> <locking bytecode hex> <TAB> <satoshis>
//   seed  <TAB> <seed hex> <TAB> <first address of m/44'/145'/0'/0>

import * as libauth from '@bitauth/libauth';

import { defaults } from './bench.mjs';
import { createSpends, createWalletSeeds } from './fixtures.mjs';
import { vmDefaults } from './vm-bench.mjs';
import { createVmWorkloads } from './vm-fixtures.mjs';

const hex = (bytes) => Buffer.from(bytes).toString('hex');
const line = (...fields) => console.log(fields.join('\t'));
const spendLine = (group, rules, spend) =>
    line('spend', group, rules, hex(spend.encoded), hex(spend.lockingBytecode), spend.valueSatoshis);

for (const scheme of ['ecdsa', 'schnorr']) {
    for (const spend of createSpends(defaults.spends, scheme, scheme === 'ecdsa' ? 101 : 202)) {
        spendLine(`verify P2PKH spend (${scheme})`, '2023', spend);
    }
}
for (const workload of createVmWorkloads(vmDefaults.spends, 900)) {
    for (const spend of workload.spends) spendLine(workload.name, workload.rules, spend);
}
for (const seed of createWalletSeeds(defaults.wallets, 303)) {
    const master = libauth.deriveHdPrivateNodeFromSeed(seed);
    const child = libauth.deriveHdPath(master, `${defaults.derivationPath}/0`);
    const publicKey = libauth.secp256k1.derivePublicKeyCompressed(child.privateKey);
    line('seed', hex(seed), libauth.publicKeyToP2pkhCashAddress({ publicKey }).address);
}

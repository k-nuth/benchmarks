// Copyright (c) 2016-present Knuth Project developers.
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

// The script virtual machines of Knuth and libauth on the same scripts:
//
//   - evaluating a spend: decode the transaction, run unlocking and locking
//     bytecode, say whether the spend is valid;
//   - debugging it: run the same scripts one operation at a time, keeping the
//     machine state after each, as a script debugger shows it.
//
// Both run consensus rules without standardness policy: the scripts under test
// are bare locking scripts, which no policy relays. Each workload runs under
// the rule set asked for, when both libraries have it; a library that refuses
// a valid spend, or lacks the rule set, is reported and not timed.

import { createVmWorkloads } from './vm-fixtures.mjs';

export const vmDefaults = { spends: 48, rounds: 7 };

const median = (values) => {
    const sorted = [...values].sort((a, b) => a - b);
    const middle = sorted.length >> 1;
    return sorted.length % 2 === 1 ? sorted[middle] : (sorted[middle - 1] + sorted[middle]) / 2;
};

const time = (run, items, rounds, now) => {
    run();
    const perItem = [];
    for (let round = 0; round < rounds; ++round) {
        const start = now();
        run();
        perItem.push(((now() - start) * 1e6) / items);
    }
    return { nsMedian: median(perItem), nsBest: Math.min(...perItem), rounds };
};

// A workload written for the 2023 limits also runs under later rules.
const runsUnder = (workload, rules) => Number(workload.rules) <= Number(rules);

const knuthMachine = (kth, rules) => {
    const F = kth.ScriptFlags;
    const upgrade = { 2023: 'bchDescartes', 2025: 'bchGalois', 2026: 'bchLeibniz' }[rules];
    if (upgrade === undefined || kth.ScriptUpgrades[upgrade] === undefined) return undefined;
    const flags = F.bip16Rule | F.bip65Rule | F.bip66Rule | F.bip68Rule | F.bip112Rule | F.bip113Rule
        | kth.ScriptUpgrades[upgrade];
    const parse = (spend) => ({
        transaction: kth.Transaction.fromData(spend.encoded),
        prevout: kth.Script.fromData(spend.lockingBytecode, false),
        value: spend.valueSatoshis,
    });
    const stepThrough = (program) => {
        const debug = kth.Interpreter.debug(program);
        if (typeof debug === 'number') throw new Error(`Knuth could not start debugging: ${debug}`);
        let steps = 0;
        let code = 0;
        while (code === 0 && debug.stepsAvailable) {
            code = debug.stepForward();
            ++steps;
        }
        return { debug, steps, code };
    };
    return {
        parse,
        evaluate: (spend) => {
            const { transaction, prevout, value } = parse(spend);
            return kth.Script.verify(transaction, 0, flags, transaction.inputs[0].script, prevout, value) === 0;
        },
        // Unlocking bytecode first, then the locking bytecode over the stack it
        // left. Every step keeps a copy of the machine, as `programHistory`.
        debug: ({ transaction, prevout, value }) => {
            const unlocking = new kth.Program(transaction.inputs[0].script, transaction, 0, flags, value);
            const first = stepThrough(unlocking);
            let steps = first.steps;
            let valid = false;
            let locking;
            let second;
            try {
                if (first.code === 0) {
                    locking = new kth.Program(prevout, first.debug.lastProgram);
                    second = stepThrough(locking);
                    steps += second.steps;
                    valid = second.code === 0 && second.debug.lastProgram.stackResult(true);
                }
            } finally {
                second?.debug.dispose();
                locking?.dispose();
                first.debug.dispose();
                unlocking.dispose();
            }
            return { steps, valid };
        },
    };
};

const libauthMachine = (libauth, rules) => {
    const create = {
        2023: libauth.createVirtualMachineBCH2023 ?? libauth.createVirtualMachineBch2023,
        2025: libauth.createVirtualMachineBch2025,
        2026: libauth.createVirtualMachineBch2026,
    }[rules];
    if (create === undefined) return undefined;
    const decode = libauth.decodeTransactionBCH ?? libauth.decodeTransactionBch;
    const vm = create(false);
    const parse = (spend) => {
        const transaction = decode(spend.encoded);
        if (typeof transaction === 'string') throw new Error(transaction);
        return {
            inputIndex: 0,
            sourceOutputs: [{ lockingBytecode: spend.lockingBytecode, valueSatoshis: spend.valueSatoshis }],
            transaction,
        };
    };
    return {
        parse,
        evaluate: (spend) => vm.verify(parse(spend)) === true,
        // `debug` returns the state after every operation of both scripts.
        debug: (program) => {
            const trace = vm.debug(program);
            return { steps: trace.length, valid: vm.stateSuccess(trace[trace.length - 1]) === true };
        },
    };
};

/**
 * @param {{ kth: object, libauth: object, rules: '2023' | '2025' | '2026',
 *           now: () => number, options?: Partial<typeof vmDefaults> }} context
 */
export const runVmBenchmarks = ({ kth, libauth, rules, now, options = {} }) => {
    const settings = { ...vmDefaults, ...options };
    const machines = { knuth: knuthMachine(kth, rules), libauth: libauthMachine(libauth, rules) };
    const results = [];
    const skip = (operation, library, reason) => results.push({ operation, library, skipped: reason });

    for (const workload of createVmWorkloads(settings.spends, 900)) {
        if ( ! runsUnder(workload, rules)) continue;
        for (const mode of ['evaluate', 'debug']) {
            const operation = `${mode}: ${workload.name}`;
            const runnable = {};
            for (const [library, machine] of Object.entries(machines)) {
                if (machine === undefined) {
                    skip(operation, library, `no ${rules} rules`);
                    continue;
                }
                // Checked before it is timed: every spend of the workload is valid.
                let refusal;
                let steps = 0;
                const inputs = mode === 'evaluate' ? workload.spends : workload.spends.map(machine.parse);
                try {
                    for (const input of inputs) {
                        if (mode === 'evaluate') {
                            if ( ! machine.evaluate(input)) { refusal = 'refuses a valid spend'; break; }
                        } else {
                            const outcome = machine.debug(input);
                            if ( ! outcome.valid) { refusal = 'refuses a valid spend'; break; }
                            steps = outcome.steps;
                        }
                    }
                } catch (error) {
                    refusal = `fails: ${error.message}`;
                }
                if (refusal !== undefined) {
                    skip(operation, library, refusal);
                    continue;
                }
                runnable[library] = { machine, inputs, steps };
            }
            for (const [library, { machine, inputs, steps }] of Object.entries(runnable)) {
                const timing = time(() => {
                    for (const input of inputs) machine[mode](input);
                }, inputs.length, settings.rounds, now);
                results.push({ operation, library, items: inputs.length, ...(mode === 'debug' ? { steps } : {}), ...timing });
            }
        }
    }
    return { settings: { ...settings, rules }, results };
};

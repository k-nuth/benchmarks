# Script and wallet operations

The same work done by Knuth and by Libauth, on the same inputs:

| Operation | What is timed |
|---|---|
| Verify a spend | Decode the transaction, parse and run the unlocking and locking scripts. P2PKH with ECDSA and with Schnorr signatures. |
| Evaluate a script | The same, for scripts that each exercise one kind of work: arithmetic, hashing, stack moves, byte strings, transaction introspection, signature checks, multisig, and numbers of hundreds of bytes. |
| Debug a script | From a parsed transaction, the state of the machine after every operation of the unlocking and then the locking script. |
| Wallet seed to first address | BIP32 derivation of `m/44'/145'/0'/0/0` and its CashAddr. |

Script workloads run under the rules of the 2023 upgrade and of the 2026 upgrade, without standardness policy.

## Inputs

[`fixtures.tsv`](fixtures.tsv) holds every input as text, so that a harness in any language measures the same work:

```
spend <TAB> group <TAB> rules <TAB> transaction hex <TAB> locking bytecode hex <TAB> satoshis
seed  <TAB> seed hex <TAB> first address
```

It is generated with fixed seeds by `wasm/export-fixtures.mjs`, using Libauth alone, outside any timed region:

```sh
cd wasm && npm install && npm run fixtures
```

## Native: Knuth against libauth-rs

Knuth, with [Conan 2](https://conan.io) and the Knuth remote configured as in the [Knuth README](https://github.com/k-nuth/kth#readme):

```sh
cd native
conan install . --build=missing -s compiler.cppstd=23
cmake --preset conan-release
cmake --build --preset conan-release
./build/Release/knuth_native_bench ../fixtures.tsv
```

libauth-rs, at the commit fixed in `libauth-rs/Cargo.toml`:

```sh
cd libauth-rs
cargo run --release -- ../fixtures.tsv
```

Both print one line per operation: `operation <TAB> rules <TAB> ns per operation`, the median of seven rounds over all the inputs of the operation, after one untimed round.

Debugging is measured through the call of each library that returns the whole trace: `interpreter::debug_run_traced` in Knuth, `vm.debug` in libauth-rs.

## WebAssembly: Knuth against Libauth

```sh
cd wasm
npm install
npm run bench            # table
node run-node.mjs --json # everything measured
```

It uses the published `@knuth/js-wasm` package and `@bitauth/libauth`: the stable release for the 2023 rules, and the prerelease line, the only one with the 2026 rules, for those. Debugging is measured through `Debugger.stepForward` in Knuth and `vm.debug` in Libauth.

## Versions

| | Version |
|---|---|
| Knuth | 1.9.0 (`native/conanfile.txt`) |
| Knuth JS-WASM | the release built on Knuth 1.9.0 (`wasm/package.json`) |
| Libauth | 3.0.0, and 3.1.0-next.8 for the 2026 rules |
| libauth-rs | commit `be3ed16` |

## Results

Added to [`results`](results) with the release of Knuth 1.9.0, one file per run with the machine it was taken on.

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

Both libraries run in one process. Every round times both, and the one that goes first changes from round to round; the raw output records which, as `firstInRound`.

It uses the published `@knuth/js-wasm` package and `@bitauth/libauth`: the stable release for the 2023 rules, and the prerelease line, the only one with the 2026 rules, for those. Debugging is measured through `Debugger.stepForward` in Knuth and `vm.debug` in Libauth.

### In a browser

```sh
cd wasm
node serve.mjs <output directory>   # prints the address to open
```

Opening `http://localhost:8377/browser.html?label=<browser name>` in a browser on the same machine runs the same benchmark in a page: the Knuth bundle loaded with a script element, Libauth as modules. The page shows the tables and posts its report, which the server writes as `browser-<browser name>-N.json`. The server sends the headers that make the page cross-origin isolated, so that the page gets the finest clock the browser has; the report records the step of that clock.

The published runs used Chrome without a window (`--headless=new`, a new profile, no extensions).

## A whole run

With everything built, `./run.sh <output directory>` runs each harness three times, the two native programs taking turns to go first, and writes the raw files that `results/summarize.py` reads. The browser runs are started by hand, as above, into the same directory.

## Versions

| | Version |
|---|---|
| Knuth | 1.10.0 (`native/conanfile.txt`) |
| Knuth JS-WASM | 4.4.1, built on Knuth 1.10.0 (`wasm/package.json`) |
| Libauth | 3.0.0, and 3.1.0-next.8 for the 2026 rules |
| libauth-rs | commit `be3ed16` |

## Results

In [`results`](results), one directory per run with the machine it was taken on, the raw output of every harness, and the tables and charts made from it.

Latest, 2026-12-09, Knuth the faster side in every operation:

| Machine | Native, 53 operations | WebAssembly, 45 operations |
|---|---|---|
| [AMD Ryzen 9 9950X3D](results/2026-12-09-ryzen-9-9950x3d) | 1.2× to 4.6×, median 2.6× | 1.3× to 10.3×, median 2.3× |
| [Apple M6](results/2026-12-09-apple-m6) | 1.2× to 4.5×, median 2.6× | 1.3× to 7.9×, median 2.2× |

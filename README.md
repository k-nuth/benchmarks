# Knuth benchmarks

Reproducible measurements of [Knuth](https://github.com/k-nuth/kth), a Bitcoin Cash full node and library, against other Bitcoin Cash software. Each benchmark has the inputs, the programs that measure each side, the versions, and the commands to run it.

| Benchmark | Compared with | Status |
|---|---|---|
| [`script-wallet`](script-wallet) | [Libauth](https://github.com/bitauth/libauth) (WebAssembly) and [libauth-rs](https://github.com/mainnet-pat/libauth-rs) (native) | Programs and inputs published. Results for Knuth 1.9.0 are added with that release. |
| `sync` | [BCHN](https://bitcoincashnode.org) | In preparation: initial synchronization of mainnet. |

## Rules these benchmarks follow

- Both sides are given the same inputs, generated once with a fixed seed.
- Before anything is timed, both sides must agree on the answers: every valid spend accepted, a damaged one refused, the same address from the same seed.
- Each library is used through its documented entry points, as an application would use it.
- Every figure comes with the versions of both sides, the machine, and how many runs it is the median of.
- A case one side cannot run is reported as such, not left out.

## License

MIT. See [LICENSE](LICENSE).

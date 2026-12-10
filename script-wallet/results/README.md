# Results

One directory per run, named after the date and the machine. Each holds the unmodified output of every harness, the machine and versions, and a `README.md` with the tables and charts.

| Run | Knuth | Machine |
|---|---|---|
| [2026-12-09-ryzen-9-9950x3d](2026-12-09-ryzen-9-9950x3d) | 1.10.0, JS-WASM 4.4.1 | AMD Ryzen 9 9950X3D, Linux |
| [2026-12-09-apple-m6](2026-12-09-apple-m6) | 1.10.0, JS-WASM 4.4.1 | Apple M6, macOS |

To make the tables and charts of a run from its raw files, the directory needs a `machine.md` first: `run.sh` writes the raw files only. It is a title line followed by the table of the machine and the versions that the report shows under "Machine and versions"; the one of a published run is the model. Then:

```sh
python3 summarize.py <run directory>
```

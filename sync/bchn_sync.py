# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

# One initial synchronization of BCHN to the tip, then a clean stop.
#
#   IBD_ROOT=<directory for the records> IBD_DATA=<directory for the data directories> \
#   IBD_BINARY=<path to bitcoind> [IBD_PEERS=public] \
#       python3 bchn_sync.py <label> <min height> [bitcoin.conf lines...]
#
# The same sampling and stop rule as knuth_sync.py: heights over JSON-RPC every
# 5 s, at the tip when blocks == headers >= min height in three samples in a
# row. Without IBD_PEERS=public the node connects only to 127.0.0.1 to
# 127.0.0.16, port 18333, where a node with the whole chain must be listening.
import base64, datetime, hashlib, json, os, pathlib, shutil, signal, subprocess, sys, time, urllib.request
label, min_height, extra = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
root = pathlib.Path(os.environ["IBD_ROOT"]).resolve()
binary = pathlib.Path(os.environ["IBD_BINARY"]).resolve()
out = root / "runs" / label
datadir = pathlib.Path(os.environ["IBD_DATA"]).resolve() / label
out.mkdir(parents=True, exist_ok=False)
if datadir.exists():
    raise SystemExit("Refusing to reuse an existing data directory")
datadir.mkdir(parents=True)
conf = out / "bitcoin.conf"
conf.write_text("\n".join([
    "server=1", "listen=0", "disablewallet=1", "txindex=0",
    "rpcbind=127.0.0.1", "rpcallowip=127.0.0.1", "rpcport=30482",
    f"debuglogfile={out}/debug.log", "logtimestamps=1", "shrinkdebugfile=0",
    *(["dnsseed=1"] if os.environ.get("IBD_PEERS") == "public" else ["dnsseed=0", *[f"connect=127.0.0.{i}:18333" for i in range(1, 17)]]),
    *extra, ""]))
start = time.monotonic()
def stamp():
    return {"utc": datetime.datetime.now(datetime.timezone.utc).isoformat(), "elapsed_s": time.monotonic() - start}
argv = [str(binary), f"-datadir={datadir}", f"-conf={conf}"]
(out / "run-manifest.json").write_text(json.dumps({**stamp(), "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
    "version": subprocess.run([str(binary), "-version"], capture_output=True, text=True).stdout.splitlines()[0],
    "argv": argv, "config": conf.read_text()}, indent=2))
def rpc(method):
    credentials = (datadir / ".cookie").read_text().strip()
    request = urllib.request.Request("http://127.0.0.1:30482/",
        data=json.dumps({"jsonrpc": "1.0", "id": 1, "method": method, "params": []}).encode(),
        headers={"Authorization": "Basic " + base64.b64encode(credentials.encode()).decode(), "Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=5) as response:
        return json.load(response)["result"]
at_tip, reached, reason = 0, None, None
last_height, last_move = None, time.monotonic()
with open(out / "node.log", "xb", buffering=0) as log, open(out / "samples.jsonl", "x", buffering=1) as samples:
    # The time of the run counts from here: what came before prepared it.
    start = time.monotonic()
    process = subprocess.Popen(argv, stdout=log, stderr=subprocess.STDOUT)
    try:
        while process.poll() is None:
            sample = stamp()
            sample["disk_free_bytes"] = shutil.disk_usage(datadir.parent).free
            try:
                sample["rss_kb"] = int([l for l in pathlib.Path(f"/proc/{process.pid}/status").read_text().splitlines() if l.startswith("VmRSS")][0].split()[1])
            except Exception:
                pass
            try:
                chain = rpc("getblockchaininfo")
                sample["blocks"], sample["headers"], sample["ibd"] = chain["blocks"], chain["headers"], chain["initialblockdownload"]
                at_tip = at_tip + 1 if chain["blocks"] == chain["headers"] and chain["blocks"] >= min_height else 0
                if (chain["blocks"], chain["headers"]) != last_height:
                    last_height, last_move = (chain["blocks"], chain["headers"]), time.monotonic()
            except Exception as error:
                sample["rpc_error"] = str(error)
                at_tip = 0
            if sample["disk_free_bytes"] < 30 * 1024**3 and reason is None:
                reason = "free disk below 30 GiB"
            if at_tip >= 3 and reason is None:
                reached, reason = stamp(), "at tip"
            if time.monotonic() - last_move > 1800 and reason is None:
                reason = f"stalled at {last_height}"
            if reason:
                if not (out / "stop-sent").exists():
                    process.send_signal(signal.SIGTERM)
                    (out / "stop-sent").write_text(json.dumps({**stamp(), "reason": reason}))
                    stop_at = time.monotonic()
                elif time.monotonic() - stop_at > 900:
                    process.kill()
            samples.write(json.dumps(sample) + "\n")
            time.sleep(5)
    finally:
        # However the loop ends, the node is stopped and waited for.
        if process.poll() is None:
            process.send_signal(signal.SIGTERM)
            try:
                process.wait(timeout=900)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
result = {**stamp(), "exit_code": process.returncode, "reason": reason, "reached_tip": reached}
size = subprocess.run(["du", "-sb", str(datadir)], capture_output=True, text=True)
if size.returncode == 0 and size.stdout.split():
    result["db_bytes"] = int(size.stdout.split()[0])
else:
    # A node that left no data still has its outcome written.
    result["db_bytes_error"] = size.stderr.strip() or "no size"
(out / "run-exit.json").write_text(json.dumps(result, indent=2))
print(json.dumps(result))

# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

# One initial synchronization of Knuth to the tip, then a clean stop.
#
#   IBD_ROOT=<directory for the records> IBD_DATA=<directory for the databases> \
#   IBD_BINARY=<path to kth> IBD_MIN_HEIGHT=<height> [IBD_OUTBOUND=8] [IBD_PERIOD=5] \
#       python3 knuth_sync.py <label> [configuration lines...]
#
# Starts the node on an empty database, asks it for its heights over JSON-RPC
# every IBD_PERIOD seconds, and takes it as at the tip when blocks == headers
# >= IBD_MIN_HEIGHT in three samples in a row. Then it stops the node and
# writes, under IBD_ROOT/runs/<label>: the configuration (ibd.cfg), what was
# run (run-manifest.json), the samples (samples.jsonl) and the outcome
# (run-exit.json). A run whose heights do not move for IBD_STALL_S seconds, or
# that leaves under 30 GiB free, is stopped and says so.
import base64, datetime, hashlib, json, os, pathlib, shutil, signal, subprocess, sys, time, urllib.request

label = sys.argv[1]
extra = sys.argv[2:]
root = pathlib.Path(os.environ["IBD_ROOT"]).resolve()
network = os.environ.get("IBD_NETWORK", "mainnet")
min_height = int(os.environ["IBD_MIN_HEIGHT"])
period = float(os.environ.get("IBD_PERIOD", "5"))
stall_s = float(os.environ.get("IBD_STALL_S", "1800"))
out = root / "runs" / label
database = pathlib.Path(os.environ["IBD_DATA"]).resolve() / label
binary = pathlib.Path(os.environ["IBD_BINARY"]).resolve()
out.mkdir(parents=True, exist_ok=False)
if database.exists():
    raise SystemExit("Refusing to reuse an existing database")
database.parent.mkdir(parents=True, exist_ok=True)
cfg = out / "ibd.cfg"
cfg.write_text("\n".join([
    f"db.directory = {database}",
    "db.db_mode = blocks",
    "node.display = log",
    "net.inbound_connections = 8",
    f"net.outbound_connections = {os.environ.get('IBD_OUTBOUND', '8')}",
    f"net.hosts_file = {out}/hosts.cache",
    "rpc.enabled = true",
    "rpc.bind = 127.0.0.1",
    "rpc.port = 8332",
    *extra, ""]))
os.chdir(out)
start = time.monotonic()
def stamp():
    return {"utc": datetime.datetime.now(datetime.timezone.utc).isoformat(), "elapsed_s": time.monotonic() - start}
argv = [str(binary), "--network", network, "--config", str(cfg), "--init_run"]
manifest = {**stamp(), "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
            "commit": os.environ.get("IBD_COMMIT", ""), "argv": argv, "config": cfg.read_text(),
            "env": {k: v for k, v in os.environ.items() if k.startswith("KTH_")}}
(out / "run-manifest.json").write_text(json.dumps(manifest, indent=2))
def rpc(method):
    credentials = (out / ".cookie").read_text().strip()
    request = urllib.request.Request("http://127.0.0.1:8332/",
        data=json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": []}).encode(),
        headers={"Authorization": "Basic " + base64.b64encode(credentials.encode()).decode(), "Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=5) as response:
        return json.load(response)["result"]
at_tip = 0
reached = None
reason = None
last_height, last_move = None, time.monotonic()
with open(out / "node.log", "xb", buffering=0) as log, open(out / "samples.jsonl", "x", buffering=1) as samples:
    # The time of the run counts from here: what came before prepared it.
    start = time.monotonic()
    process = subprocess.Popen(argv, stdout=log, stderr=subprocess.STDOUT)
    (out / "node.pid").write_text(str(process.pid))
    try:
        while process.poll() is None:
            sample = stamp()
            sample["disk_free_bytes"] = shutil.disk_usage(database.parent).free
            try:
                sample["rss_kb"] = int([l for l in pathlib.Path(f"/proc/{process.pid}/status").read_text().splitlines() if l.startswith("VmRSS")][0].split()[1])
            except Exception:
                pass
            try:
                chain = rpc("getblockchaininfo")
                sample["blocks"], sample["headers"] = chain["blocks"], chain["headers"]
                if chain["blocks"] == chain["headers"] and chain["blocks"] >= min_height:
                    at_tip += 1
                else:
                    at_tip = 0
                if (chain["blocks"], chain["headers"]) != last_height:
                    last_height, last_move = (chain["blocks"], chain["headers"]), time.monotonic()
            except Exception as error:
                sample["rpc_error"] = str(error)
                at_tip = 0
            if sample["disk_free_bytes"] < 30 * 1024**3 and reason is None:
                reason = "free disk below 30 GiB"
            if at_tip >= 3 and reason is None:
                reached = stamp()
                reason = "at tip"
            if time.monotonic() - last_move > stall_s and reason is None:
                reason = f"stalled at {last_height}"
            if reason:
                if not (out / "stop-sent").exists():
                    process.send_signal(signal.SIGINT)
                    (out / "stop-sent").write_text(json.dumps({**stamp(), "reason": reason}))
                    stop_at = time.monotonic()
                elif time.monotonic() - stop_at > 900:
                    process.kill()
                    sample["action"] = "SIGKILL after 15 min"
            samples.write(json.dumps(sample) + "\n")
            time.sleep(period)
    finally:
        # However the loop ends, the node is stopped and waited for.
        if process.poll() is None:
            process.send_signal(signal.SIGINT)
            try:
                process.wait(timeout=900)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
result = {**stamp(), "exit_code": process.returncode, "reason": reason, "reached_tip": reached}
size = subprocess.run(["du", "-sb", str(database)], capture_output=True, text=True)
if size.returncode == 0 and size.stdout.split():
    result["db_bytes"] = int(size.stdout.split()[0])
else:
    # A node that left no database still has its outcome written.
    result["db_bytes_error"] = size.stderr.strip() or "no size"
(out / "run-exit.json").write_text(json.dumps(result, indent=2))
print(json.dumps(result))

#!/usr/bin/env python3
# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

"""Make the regtest chain and the transactions of the benchmark.

    python3 chain.py <BCHN JSON-RPC URL> <cookie file> <generate program> <transactions> <directory>

Against a BCHN node started on regtest with an empty data directory:

1. mines blocks whose rewards go to the key of the generate program, and 100
   more so that those rewards can be spent;
2. spends each reward into 2,500 outputs and mines those transactions;
3. writes <directory>/transactions.txt: one transaction for each of those
   outputs, of one input and two outputs, none of them sent to the node.

The node is left with the chain every node of the benchmark starts from.
"""
import base64
import hashlib
import json
import os
import subprocess
import sys
import time
import urllib.request

FAN = 2500


def main(url, cookie_file, generate, wanted, directory):
    # A node just started takes a moment to write its cookie and to answer.
    for _ in range(60):
        if os.path.exists(cookie_file) and os.path.getsize(cookie_file) > 0:
            break
        time.sleep(1)
    else:
        raise SystemExit(f"{cookie_file} did not appear: is the node running?")
    cookie = open(cookie_file).read().strip()

    def rpc(method, *params):
        request = urllib.request.Request(
            url, data=json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": list(params)}).encode(),
            headers={"Authorization": "Basic " + base64.b64encode(cookie.encode()).decode(),
                     "Content-Type": "application/json"})
        try:
            answer = json.load(urllib.request.urlopen(request, timeout=600))
        except urllib.error.HTTPError as e:
            answer = json.load(e)
        if answer.get("error"):
            raise SystemExit(f"{method}: {answer['error']}")
        return answer["result"]

    # The address of the key, in the old format, which needs no more than SHA-256.
    key_hash = bytes.fromhex(subprocess.check_output([generate, "key"]).decode().strip())
    payload = b"\x6f" + key_hash
    payload += hashlib.sha256(hashlib.sha256(payload).digest()).digest()[:4]
    digits = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"
    number, address = int.from_bytes(payload, "big"), ""
    while number:
        number, digit = divmod(number, 58)
        address = digits[digit] + address

    for attempt in range(60):
        try:
            blocks = rpc("getblockcount")
            break
        except (OSError, SystemExit):
            # Not listening yet, or still loading.
            if attempt == 59:
                raise
            time.sleep(1)
    if blocks != 0:
        raise SystemExit("the node already has blocks")
    rewards = -(-wanted // FAN)
    os.makedirs(directory, exist_ok=True)
    path = lambda name: os.path.join(directory, name)
    with open(path("rewards.txt"), "w") as out:
        for block_hash in rpc("generatetoaddress", rewards, address):
            coinbase = rpc("getblock", block_hash, 2)["tx"][0]
            out.write(f"{coinbase['txid']} 0 {round(coinbase['vout'][0]['value'] * 1e8)}\n")
    rpc("generatetoaddress", 100, address)

    subprocess.check_call([generate, "spend", str(FAN), path("rewards.txt"), path("fan.txt"), path("coins.txt")])
    for line in open(path("fan.txt")):
        rpc("sendrawtransaction", line.strip())
    while rpc("getmempoolinfo")["size"]:
        rpc("generatetoaddress", 1, address)

    coins = open(path("coins.txt")).readlines()[:wanted]
    open(path("coins.txt"), "w").writelines(coins)
    subprocess.check_call([generate, "spend", "2", path("coins.txt"), path("transactions.txt"), path("unused.txt")])
    os.remove(path("unused.txt"))
    print(json.dumps({"blocks": rpc("getblockcount"), "best block": rpc("getbestblockhash"),
                      "transactions": len(coins)}))


if __name__ == "__main__":
    if len(sys.argv) != 6:
        raise SystemExit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5])

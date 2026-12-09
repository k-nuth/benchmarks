#!/usr/bin/env python3
# Copyright (c) 2016-present Knuth Project developers.
# Distributed under the MIT software license, see the accompanying
# file COPYING or http://www.opensource.org/licenses/mit-license.php.

"""Send transactions to a node through JSON-RPC and time how fast it takes them.

    python3 submit.py <JSON-RPC URL> <cookie file> <transactions file> <connections> <output JSON>

The file has one transaction per line, in hexadecimal, each after the ones it
spends from (collect.py writes it). Every transaction goes in its own
`sendrawtransaction` call over a connection that is kept open.

With more than one connection the transactions are dealt among them so that
one that spends from another of the file travels on the same connection,
after it: no call is refused for arriving before the transaction it needs.
Each connection is driven by its own process.

The requests are built before the clock starts. The time is from the first
byte sent to the last answer read.
"""
import base64
import hashlib
import json
import multiprocessing
import queue as queues
import socket
import struct
import sys
import time
import urllib.parse


# Seconds a connection waits for the node before its worker gives up.
SILENCE = 120


def spends_and_hash(raw):
    at = 4

    def count():
        nonlocal at
        first = raw[at]
        at += 1
        if first < 0xfd:
            return first
        size = {0xfd: 2, 0xfe: 4, 0xff: 8}[first]
        at += size
        return int.from_bytes(raw[at - size:at], 'little')

    spends = []
    for _ in range(count()):
        spends.append(raw[at:at + 32])
        at += 36
        script = count()
        at += script + 4
    return spends, hashlib.sha256(hashlib.sha256(raw).digest()).digest()


def deal(lines, connections):
    """Lists of positions, one per connection: whole families, in file order."""
    parent = list(range(len(lines)))

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    where = {}
    for i, line in enumerate(lines):
        spends, txid = spends_and_hash(bytes.fromhex(line))
        where[txid] = i
        for spent in spends:
            if spent in where:
                parent[root(i)] = root(where[spent])
    families = {}
    for i in range(len(lines)):
        families.setdefault(root(i), []).append(i)
    shares = [[] for _ in range(connections)]
    for family in sorted(families.values(), key=len, reverse=True):
        min(shares, key=len).extend(family)
    return [sorted(share) for share in shares]


def request(host, authorization, number, line):
    body = ('{"jsonrpc":"2.0","id":%d,"method":"sendrawtransaction","params":["%s"]}' % (number, line)).encode()
    return (f'POST / HTTP/1.1\r\nHost: {host}\r\nAuthorization: Basic {authorization}\r\n'
            f'Content-Type: application/json\r\nContent-Length: {len(body)}\r\n\r\n').encode() + body


def answer(reader):
    """The body of the next HTTP answer of the connection."""
    length = None
    while True:
        header = reader.readline()
        if not header:
            raise SystemExit('the node closed the connection')
        if header in (b'\r\n', b'\n'):
            break
        name, _, value = header.partition(b':')
        if name.strip().lower() == b'content-length':
            length = int(value)
    if length is None:
        raise SystemExit('an answer without its length')
    return reader.read(length)


def accepted(body):
    try:
        reply = json.loads(body)
    except ValueError:
        return False
    return isinstance(reply, dict) and reply.get('error') is None and isinstance(reply.get('result'), str)


def worker(address, requests, ready, start, out):
    connection = socket.create_connection(address, timeout=SILENCE)
    connection.settimeout(None)
    connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    # A node that stops answering ends the worker instead of holding it for ever.
    for option in (socket.SO_RCVTIMEO, socket.SO_SNDTIMEO):
        connection.setsockopt(socket.SOL_SOCKET, option, struct.pack('ll', SILENCE, 0))
    reader = connection.makefile('rb')
    ready.put(True)
    start.wait()
    refused, slowest = [], 0.0
    for data in requests:
        sent = time.perf_counter()
        connection.sendall(data)
        body = answer(reader)
        # Reading the answer is part of the call, as in the other clients.
        if not accepted(body):
            refused.append(body.decode(errors='replace')[:300])
        slowest = max(slowest, time.perf_counter() - sent)
    finished = time.perf_counter()
    connection.close()
    out.put((finished, refused[:5], len(refused), slowest))


def main(url, cookie_file, transactions_file, connections, output):
    parts = urllib.parse.urlparse(url)
    authorization = base64.b64encode(open(cookie_file).read().strip().encode()).decode()
    lines = [line.strip() for line in open(transactions_file) if line.strip()]
    if not lines:
        raise SystemExit(f'{transactions_file} has no transactions')
    shares = deal(lines, connections)
    work = [[request(parts.netloc, authorization, i, lines[i]) for i in share] for share in shares]
    context = multiprocessing.get_context('fork')
    start, ready, queue = context.Event(), context.Queue(), context.Queue()
    processes = [context.Process(target=worker, args=((parts.hostname, parts.port), w, ready, start, queue))
                 for w in work]
    for process in processes:
        process.start()

    def collect(source, what):
        """One item from each worker, or the end of the run if one of them fails."""
        items = []
        while len(items) < len(processes):
            try:
                items.append(source.get(timeout=1.0))
            except queues.Empty:
                # A worker that ended without its item will never give one.
                if any(process.exitcode not in (None, 0) for process in processes):
                    for process in processes:
                        process.terminate()
                    raise SystemExit(f'a connection failed: {what}')
        return items

    # The clock starts when every worker has its connection.
    collect(ready, 'not connected')
    began = time.perf_counter()
    start.set()
    out = collect(queue, 'no result')
    for process in processes:
        process.join()
    seconds = max(o[0] for o in out) - began
    refused = [r for o in out for r in o[1]]
    accepted = len(lines) - sum(o[2] for o in out)
    result = {
        'connections': connections,
        'transactions': len(lines),
        'bytes': sum(len(line) // 2 for line in lines),
        'accepted': accepted,
        'refused': len(lines) - accepted,
        'seconds': seconds,
        'accepted per second': accepted / seconds,
        'slowest call, ms': max(o[3] for o in out) * 1000,
        'largest share': max(len(share) for share in shares),
        'first refusals': refused[:5],
    }
    json.dump(result, open(output, 'w'), indent=1)
    print(json.dumps({k: v for k, v in result.items() if k != 'first refusals'}))
    for r in refused[:3]:
        print('refused:', r, file=sys.stderr)


if __name__ == '__main__':
    if len(sys.argv) != 6:
        raise SystemExit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5])

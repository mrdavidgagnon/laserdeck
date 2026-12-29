#!/usr/bin/env python3
"""Four virtual Ether Dreams on this machine. Records every point the app sends.

  python3 tests/fake_etherdream.py out_dir [count]

With - as out_dir nothing is saved. Otherwise each point is saved as (seconds, x, y, r, g, b) in out_dir/dac<N>.bin, float32.
"""
import socket, struct, sys, threading, time, os
out = sys.argv[1]; count = int(sys.argv[2]) if len(sys.argv) > 2 else 4; os.makedirs(out, exist_ok=True) if out != "-" else None; T0 = time.time(); CAP = 1799

class Dac:
    def __init__(s, n):
        s.n, s.port, s.f = n, 7765 + n, open(f"{out}/dac{n}.bin" if out != "-" else os.devnull, "wb"); s.play = 0; s.rate = 30000; s.full = 0; s.count = 0; s.t = time.time(); s.under = 0
        threading.Thread(target=s.serve, daemon=True).start()
    def drain(s):
        now = time.time()
        if s.play == 2:
            used = int((now - s.t) * s.rate)
            if used > 0:
                s.t += used / s.rate
                if used >= s.full and s.full >= 0: s.count += s.full; s.full = 0; s.play = 0; s.under = 2      # real units stop on underflow
                else: s.full -= used; s.count += used
        else: s.t = now
    def status(s): s.drain(); return struct.pack("<BBBBHHHHII", 0, 0, s.play, 0, 0, s.under, 0, s.full, s.rate, s.count)
    def beacon(s): return bytes([2, 0, 0, 0, 0, 0x10 + s.n]) + struct.pack("<HHHI", 0, s.n, CAP, 100000) + s.status()
    def serve(s):
        l = socket.socket(); l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); l.bind(("0.0.0.0", s.port)); l.listen(2)
        while True:
            c, _ = l.accept(); c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            try: s.client(c)
            except (ConnectionError, OSError): pass
            s.play = 0; s.full = 0
    def client(s, c):
        def rd(n):
            b = b""
            while len(b) < n:
                k = c.recv(n - len(b))
                if not k: raise ConnectionError
                b += k
            return b
        def ack(op, r=b"a"): c.sendall(r + op + s.status())
        ack(b"?")
        while True:
            op = rd(1)
            if op == b"d":
                n = struct.unpack("<H", rd(2))[0]; raw = rd(18 * n); s.drain()
                if s.full + n > CAP: ack(op, b"F"); continue
                now = time.time() - T0; rec = bytearray()
                for k in struct.iter_unpack("<HhhHHHHHH", raw): rec += struct.pack("<6f", now, k[1], k[2], k[3], k[4], k[5])
                s.f.write(rec); s.f.flush(); s.full += n; ack(op)
            elif op == b"b": _, s.rate = struct.unpack("<HI", rd(6)); s.play = 2; s.t = time.time(); s.under = 0; ack(op)
            elif op == b"q": s.rate = struct.unpack("<I", rd(4))[0]; ack(op)
            elif op == b"p": s.play = 1; s.full = 0; s.under = 0; ack(op)
            elif op == b"s": s.play = 0; ack(op)
            elif op == b"v": c.sendall(b"virtual".ljust(32, b"\0"))
            else: ack(op)

dacs = [Dac(i) for i in range(count)]
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
print("virtual Ether Dreams ready", flush=True)
while True:
    for d in dacs: u.sendto(d.beacon(), ("127.0.0.1", 7654))
    time.sleep(1)

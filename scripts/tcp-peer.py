"""Host side of scripts/net-tcp.beer: QEMU runs with
  -netdev user,id=net0,hostfwd=tcp:127.0.0.1:5555-:5555

usage: python3 scripts/tcp-peer.py
- 127.0.0.1:7000 (the guest's 10.0.2.2:7000) echoes what it gets;
- 7001 is a sink: reads to EOF, checks the bytes are (i * 7) & 255,
  answers "ok N" or "bad N" and closes;
- 7002 is a source: sends 200000 such bytes and closes;
- meanwhile it keeps connecting to 127.0.0.1:5555 (the guest's listener)
  until a line comes back echoed, then once more to close from the host.
"""
import socket, threading, time

N = 200000
PATTERN = bytes((i * 7) & 255 for i in range(N))

def serve(port, handle):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", port))
    s.listen(4)
    def loop():
        while True:
            c, _ = s.accept()
            threading.Thread(target=handle, args=(c,), daemon=True).start()
    threading.Thread(target=loop, daemon=True).start()

def echo(c):
    n = 0
    while True:
        d = c.recv(65536)
        if not d:
            break
        n += len(d)
        c.sendall(d)
    print("HOST-ECHOED", n, flush=True)
    c.close()

def sink(c):
    buf = bytearray()
    t0 = time.time()
    while True:
        d = c.recv(65536)
        if not d:
            break
        buf += d
    ok = bytes(buf) == PATTERN[:len(buf)]
    print("HOST-SINK", len(buf), ok, "%.2f s" % (time.time() - t0), flush=True)
    c.sendall(b"%s %d" % (b"ok" if ok else b"bad", len(buf)))
    c.close()

def source(c):
    t0 = time.time()
    c.sendall(PATTERN)
    c.shutdown(socket.SHUT_WR)
    print("HOST-SOURCE sent", N, "%.2f s" % (time.time() - t0), flush=True)
    c.recv(16)
    c.close()

serve(7000, echo)
serve(7001, sink)
serve(7002, source)

end = time.time() + 240
while time.time() < end:
    try:
        c = socket.create_connection(("127.0.0.1", 5555), timeout=2)
        c.settimeout(5)
        c.sendall(b"hello guest\n")
        d = c.recv(100)
        c.close()
        if d:
            print("HOST-GOT", d, flush=True)
            break
    except OSError:
        pass
    time.sleep(1)
time.sleep(240)

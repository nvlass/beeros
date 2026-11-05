"""Host side of scripts/net-udp.beer: QEMU runs with
  -netdev user,id=net0,hostfwd=udp:127.0.0.1:5555-:5555,hostfwd=udp:127.0.0.1:5556-:5556

usage: python3 scripts/udp-peer.py DELAY
- answers every datagram beeros sends to 10.0.2.2:6000 (the host's
  127.0.0.1:6000) with b"hello back: " + what it got;
- after DELAY seconds sends 5, 1000 and 1472 bytes to beeros's echo server
  (127.0.0.1:5555 -> guest 5555) and checks each echo;
- then one datagram to 5556, where nothing listens.
"""
import socket, sys, threading, time

delay = float(sys.argv[1])

def answer():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.bind(("127.0.0.1", 6000))
    s.settimeout(1.0)
    end = time.time() + delay + 120
    while time.time() < end:
        try:
            data, addr = s.recvfrom(2048)
        except socket.timeout:
            continue
        print("HOST-GOT", data, flush=True)
        s.sendto(b"hello back: " + data, addr)

threading.Thread(target=answer, daemon=True).start()
time.sleep(delay)

c = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
c.settimeout(3.0)
for n in (5, 1000, 1472):
    payload = bytes((i * 7) & 255 for i in range(n))
    t0 = time.time()
    c.sendto(payload, ("127.0.0.1", 5555))
    try:
        data, _ = c.recvfrom(2048)
        print("HOST-ECHO", n, data == payload, "%.1f ms" % ((time.time() - t0) * 1000), flush=True)
    except socket.timeout:
        print("HOST-ECHO", n, "timeout", flush=True)

c.sendto(b"anyone?", ("127.0.0.1", 5556))
print("HOST-SENT-5556", flush=True)
time.sleep(120)

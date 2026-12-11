# Networking

Status: frame interface and virtio-net driver done (`lib/net.beer`,
`lib/virtio_net.beer`; ARP and ping to QEMU's slirp gateway work on
virt-riscv and virt-armv7); one native (`beer.net.native/checksum`);
measurements of a beerlang stack's hot paths. Stack: receiver tasks,
ARP, IPv4, ICMP echo, UDP sockets, a DNS resolver and TCP
(`lib/arp.beer`, `ipv4.beer`, `icmp.beer`, `udp.beer`, `dns.beer`,
`tcp.beer`, `checksum.beer`).

Two interfaces, because network hardware comes in two shapes: devices that
run TCP/IP themselves (you ask them for connections) and devices that move
raw Ethernet frames (you need your own TCP/IP stack). Consumers above
(`beer.tcp`-style sockets, an HTTP client, the REPL over the network) only
see the socket interface; frame devices get there through a stack.

```
 apps ── socket interface ─┬─ offload devices: ESP32 (ESP-AT), W5500
                           └─ TCP/IP stack ── frame interface ─┬─ virtio-net (QEMU)
                                                               ├─ ESP32 (ESP-Hosted)
                                                               └─ on-board Ethernet MAC
```

## Socket interface (offload)

A network device map, like the block-device map:

```clojure
{:name "wifi0"
 :connect!   (fn [host port] conn)        ; TCP; throws ex-info on failure
 :send!      (fn [conn buf off len] n)    ; ByteBuffer
 :recv!      (fn [conn buf off len] n)    ; 0 = nothing yet, nil = closed
 :close!     (fn [conn])
 :listen!    (fn [port] listener)         ; optional
 :status     (fn [] {:up? true :ip "192.168.1.20" ...})}
```

Plus device-specific setup (`join-wifi!` with SSID/password) outside the map.

### ESP32 as a Wi-Fi co-processor (ESP-AT)

The first target for the ZX LISP Machine. Espressif's ESP-AT firmware
speaks AT commands over UART: `AT+CWJAP` joins a network,
`AT+CIPSTART` opens a TCP connection, `AT+CIPSEND` / `+IPD` move data.
The ESP32 runs Wi-Fi, WPA, DHCP, DNS and TCP; beeros only needs a command
parser in beerlang on a UART. ESP32-C3/C6 are RISC-V too.

Limits: a handful of simultaneous connections, throughput bounded by the
UART (a few Mbit/s at high baud), no raw packets.

### W5500 (wired, offload)

SPI Ethernet chip with a hardware TCP/IP stack (8 sockets). Same
socket-interface shape as ESP-AT; needs an SPI driver on the board.

## Frame interface (raw Ethernet)

```clojure
{:name "eth0" :mac [0x52 0x54 0 0x12 0x34 0x56] :mtu 1500
 :send-frame! (fn [buf off len])
 :recv-frame! (fn [buf off] len-or-nil)   ; nil = no frame waiting
 :wait!       (fn [])}                    ; optional: park until a frame may be there
```

`beer.net`'s receiver task calls `:wait!` when `recv-frame!` returns nil,
or yields (polls) for an interface without one.

Backends: virtio-net under QEMU (same virtqueue code as virtio-blk and
virtio-input), ESP32 running ESP-Hosted over SPI/SDIO (the ESP32 becomes a
Wi-Fi NIC), on-board MACs on generic boards.

`beer.net` (`lib/net.beer`) keeps the registry: `register-device!`,
`device`, `devices`, plus `frame-max` (1514) and `mac->string`. A frame
is the Ethernet header and payload, no FCS; `recv-frame!` copies into
the caller's ByteBuffer (it throws if the frame doesn't fit), so buffer
ownership never crosses the interface.

### virtio-net (`beer.virtio-net`)

`lib/virtio_net.beer`, on `beer.virtio`, loaded at boot: every device
becomes `eth0`, `eth1`, ... in slot order (`attach!` again re-initialises
them). `make run NET=1` (and `run-gfx`) attaches one on QEMU's user
network: guest 10.0.2.15, gateway 10.0.2.2, DNS 10.0.2.3.

- Queue 0 receives, queue 1 transmits; each descriptor points at a fixed
  1536-byte slot in its queue's extra memory: the 12-byte virtio-net
  header (VERSION_1 always has `num_buffers`), then the frame. 32
  receive slots stay posted; 16 transmit slots on a free list.
- Only `MAC` is negotiated: no checksum offload, GSO or merged receive
  buffers, so frames go through unchanged. (Checksum offload would make
  the device fill TCP/UDP checksums — another way to skip the hot path,
  but only on virtio.)
- `recv-frame!` takes one used receive slot, copies the frame out and
  re-posts the slot; `send-frame!` takes a free transmit slot (reclaiming
  finished ones first, yielding if none), copies in and notifies.
  `:stats` counts frames and bytes.
- Receiving sleeps on the device's interrupt (`:irq`, enabled at
  `attach!`): `wait!` acknowledges the device (`InterruptACK`; one line
  for both queues), `irq-done!`, then `irq-wait!` unless a frame is
  already in the used ring. Transmit completions don't interrupt (the
  avail ring's NO_INTERRUPT flag, `beer.virtio/quiet!`); `take-slot!`
  polls for them. On a board without interrupts (`beer.mem/irqs?`
  false: virt-aarch64) there's no `:wait!` and the receiver polls.
  Idle with the network up, QEMU went from ~95% host CPU (polling) to
  0-3%; TCP throughput is within run-to-run noise (2026-12-11).

`scripts/net-smoke.beer` ARPs for 10.0.2.2 and sends ten ICMP echoes:
~430 µs round trip on both boards (mostly slirp's own time).

### Receiving and ARP

`beer.net` also holds what every protocol shares:

- **Addresses**: `(configure! "eth0" {:ip "10.0.2.15" :prefix 24
  :gateway "10.0.2.2" :dns "10.0.2.3"})`, stored as integers (`ip`, `ip->string`,
  `netmask`, `on-link?`). At boot `/etc/init.beer` applies `:net` from
  `/etc/beeros.edn` (`{:native true :interfaces {"eth0" {...}}}`, QEMU's
  user network there) to the interfaces that exist and calls `start!`.
  DHCP later.
- **Receivers**: `start!` spawns one task per interface (a generation
  counter stops the old ones, as in beer.virtio-input). It takes a frame
  into its own buffer, drops it unless it's addressed to the interface's
  MAC or broadcast, and calls the handler for its EtherType
  (`handle!`), then yields. Handlers run in the receiver task and must
  copy out what they keep: the buffer is reused. A throwing handler is
  counted, not fatal. `(stats "eth0")`: `:frames :not-ours :unknown
  :errors :last-error`.
- **Sending**: `(send-frame! dev dst-mac ethertype buf len)` writes the
  Ethernet header into `buf[0..14)` (layers build their payload from
  `eth-hdr` on, so nothing is copied) and pads to 60 bytes.

`beer.arp` (`lib/arp.beer`) is the handler for 0x0806. It answers
requests for our address, learns the sender of anything aimed at us
(and refreshes entries it already has, RFC 826), ignores 0.0.0.0 probes;
the cache (`entries`, `flush!`) keeps entries 5 minutes. `(resolve
"eth0" "10.0.2.2")` answers from the cache or sends a request and waits
(yielding) for the receiver to fill it in: 3 tries of 1 s, then nil.
It runs in the caller's task, so a sender waiting for an address blocks
only itself; IPv4 output will call it for the next hop (the gateway when
the address is off-link).

`scripts/net-arp.beer`, on both boards: slirp's ARP request for us
answered (then 10 forwarded UDP datagrams arrive), the gateway resolved
in ~2 ms, an absent host gives nil after 3 s, a cached lookup ~200 µs
(most of it parsing the address string; pass integers on hot paths).

### IPv4 and ICMP

`beer.ipv4` (`lib/ipv4.beer`), the handler for 0x0800. A packet stays in
the frame buffer: its header starts at `beer.net/eth-hdr` and accessors
read it in place (`src`, `dst`, `proto`, `payload-off`, `payload-len`,
...), so nothing is parsed into a map (the measurements' 3.3x).

- Input drops, and counts in `beer.net/stats`, malformed headers, bad
  header checksums, packets for other addresses (ours, 255.255.255.255
  and the subnet broadcast are accepted) and fragments (no reassembly);
  the rest goes to the handler for its protocol (`handle!`, `(f dev
  buf)`), else `:ip-unknown-proto`.
- `(send! dst proto buf len)`: the payload is already at `data-off`
  (34) in buf; `route` picks the interface whose subnet holds dst, else
  the first with a gateway, and the next hop is resolved with
  `beer.arp/resolve` (waits, yielding; throws "host unreachable"). DF is
  set and nothing is fragmented: payloads over MTU-20 throw.
- `(reply! dev buf out proto len)` answers from a handler through the
  incoming frame's source MAC. Handlers run in the receiver task, which
  is also what delivers ARP replies, so they must not wait on
  `resolve`.
- `pseudo-sum` is the TCP/UDP pseudo-header, for `checksum`'s init.

`beer.icmp` (`lib/icmp.beer`) answers echo requests and offers `(ping
"10.0.2.2" n)` (prints, returns round trips in µs, nil when lost);
other ICMP types are counted and dropped.

`scripts/net-ip.beer`, same on both boards:

| | virt-riscv | virt-armv7 |
|---|---|---|
| ping 10.0.2.2 (gateway) | ~1.0 ms | ~1.1 ms |
| ping 8.8.8.8 (off-link, via slirp to the Internet) | 20-30 ms | 20-28 ms |
| ping 10.0.2.2, pure checksum | ~1.2 ms | ~1.3 ms |
| ping 10.0.2.99 (absent) | "host unreachable" after 3 s | same |
| echo request on a fake interface | answered, checksums valid | same |
| bad header checksum | counted, dropped | same |

The first ping of a run takes 6-7 ms (ARP plus first-call costs). Raw
frames did a round trip in ~430 µs (`scripts/net-smoke.beer`), so the
stack adds ~0.6 ms per ping in QEMU, both ways through route, header
writing, the receiver's dispatch and its stats. That's the next place
to look when throughput matters; small packets are bound by per-packet
work, as measured.

### UDP

`beer.udp` (`lib/udp.beer`), the handler for protocol 17. A socket is a
bound port and a channel of datagrams:

```clojure
(def s (beer.udp/open))                      ; ephemeral port (49152 up); (open 5555) to bind
(beer.udp/send! s "10.0.2.2" 6000 "hello")   ; string or ByteBuffer (or buf off len)
(beer.udp/recv! s 3000)                      ; {:from ip :port p :data ByteBuffer}, nil on timeout
(beer.udp/close! s)
```

- Input checks lengths and the checksum (0 means the sender sent none),
  copies the payload out of the frame buffer (`slice`) and `offer!`s
  it to the socket's channel (32 deep); when it's full the datagram is
  dropped and counted (`:dropped` on the socket, `:udp-dropped`). No
  socket: `:udp-no-port` and an ICMP port unreachable back to the sender
  (`beer.icmp/port-unreachable!`).
- Output always fills in the checksum (pseudo-header through
  `beer.ipv4/source`, the address on dst's route), up to 1472 bytes.
- `recv!` waits on the channel, or polls and yields until a timeout:
  beerlang has no timeout channel. `close!` closes the channel, so a
  task blocked in `recv!` gets nil and can stop.
- `(echo-server! port)` echoes in its own task; close its socket to stop.

`scripts/net-udp.beer` with `scripts/udp-peer.py` on the host (slirp
forwards host 127.0.0.1:5555/5556 to the guest; the guest reaches the
host's 127.0.0.1 as 10.0.2.2), same on both boards: echoes of 5, 1000
and 1472 bytes come back intact (~1.5 ms, the first ~10 ms with slirp's
ARP); a datagram to 10.0.2.2:6000 reaches the host and the reply
arrives on the ephemeral port; port 5556 answers port unreachable; on
the fake interface a good and a checksum-less datagram are delivered, a
bad one dropped, and 40 into a 32-deep queue drop 8. slirp drops a
datagram whose ARP request for the guest goes unanswered for ~1 s, so
the host side must start after the interface is up (as on a real LAN).

### DNS

`beer.dns` (`lib/dns.beer`), a stub resolver over `beer.udp`: A records
only, from the servers in the interfaces' `:dns` (`configure!`;
`/etc/beeros.edn` has slirp's 10.0.2.3, which forwards to the host's
resolver).

- `(lookup "example.com")` → `{:addrs [ip ...]}` or `{:error kw}`
  (`:no-such-name`, also for a name with no A records; `:timeout`;
  `:no-servers`; a server's rcode). `(resolve name)` → the first
  address, or throws. Answers are cached for their (smallest) TTL;
  `flush!`.
- Each server gets 2 tries of 2 s, one fresh socket per try (closed in
  `finally`); replies must come from the server and carry the query's
  id. An unreachable server (ARP fails) counts as no answer.
- The parser skips compressed names and takes the A records among the
  answers, so CNAME chains the server resolves just work; a truncated or
  garbled reply parses as nil (no answer) instead of throwing.
- It installs itself as `beer.net`'s resolver: `beer.net/ip` sends
  anything that isn't a dotted quad (`dotted?`) through it, so
  `(beer.icmp/ping "dns.google")` and `(beer.udp/send! s "host" ...)`
  take names. Like ARP it waits, so not from a `beer.net` handler.

`scripts/net-dns.beer`, both boards: example.com resolves in 20-60 ms
(the host's resolver), cached in ~100 µs; www.github.com (a CNAME) and
`ping "dns.google"` work; a .invalid name gives `:no-such-name`; no
server `:no-servers`; a server that never answers (10.0.2.2) times out
in 4 s, an absent one (10.0.2.99, ARP fails too) in 6 s. (1.1.1.1 is
unreachable from this network, host included, so names that resolve to
it are no good for tests.)

### TCP

`beer.tcp` (`lib/tcp.beer`), the handler for protocol 6:

```clojure
(def c (beer.tcp/connect "example.com" 80))      ; waits for the handshake; throws :refused/:timeout
(beer.tcp/send! c "HEAD / HTTP/1.0\r\n\r\n")  ; string or ByteBuffer; waits while the buffer is full
(beer.tcp/recv! c 5000)                          ; next ByteBuffer; nil at the end (or on timeout)
(beer.tcp/close! c)                              ; FIN after the queued data; doesn't wait
(def l (beer.tcp/listen 7777)) (beer.tcp/accept l)
(beer.tcp/echo-server! 5555)                     ; echoes every connection in its own task
(beer.tcp/connections)                           ; addresses, state, windows, rto, for the REPL
```

- **Connections.** `{:key [lport rip rport] :tcb (atom {...}) :lock
  :rx}`. The receiver task (segments), the caller's task (`send!`,
  `recv!`, `close!`) and a timer task all change the TCB, each holding
  the connection's lock (beerlang preempts at function entries and
  jumps, so `swap!` alone wouldn't keep a segment's updates together).
  The next hop's MAC is resolved at `connect` (taken from the SYN for
  accepted connections) and kept in the TCB, so handlers never wait on
  ARP.
- **Sending.** `send!` copies into a 16 KB ring (the unacked and unsent
  bytes from `snd-una`) and sends what `min(peer window, cwnd)` allows,
  MSS-sized, PSH on every segment (no Nagle). Retransmission per RFC
  6298 (RTT from one timed segment at a time, Karn; RTO 200 ms to 60 s,
  doubling), go-back to `snd-una` on a timeout; slow start, congestion
  avoidance and fast retransmit on 3 duplicate ACKs (RFC 5681,
  simplified: no fast recovery); 1-byte probes into a zero window.
  Gives up after 8 retransmissions (4 for a SYN: `connect` fails after
  ~31 s).
- **Receiving.** In-order data only: an out-of-order segment is dropped
  and re-ACKed (`:tcp-out-of-order`), and the sender's retransmission
  fills the gap. Each data segment is ACKed at once (no delayed ACKs).
  Data goes into `:rx` (a channel, 64 chunks) and counts against a 16 KB
  window; `recv!` frees it and sends a window update when that opens
  the window by an MSS. A FIN closes `:rx`, so `recv!` returns nil.
- **Segments that are out of window** still have their ACK processed
  (RFC 9293 allows it for a zero window; for a resent FIN that also
  acknowledges ours it saves a retransmission, as Linux does).
- No window scaling, SACK, timestamps or urgent data; the MSS option
  only. A RST is checked against the window (not RFC 5961's exact
  match); a SYN in a synchronized state gets a challenge ACK. TIME-WAIT
  lasts 10 s.
- The timer task wakes every 50 ms (`sleep`, so it costs nothing in
  between) for retransmissions and TIME-WAIT.

`scripts/net-tcp.beer` with `scripts/tcp-peer.py` on the host, same on
both boards: connect (5 ms; ~60 ms with the gateway's ARP), echo, FIN
and TIME-WAIT; 200 KB to a host sink, checked there, in 410-560 ms
(~400 KB/s); 200 KB from a host source, checked here, in 310-390 ms
(~550 KB/s); a closed host port is refused; the host reaches
`echo-server!` through slirp's hostfwd; `HEAD /` to example.com gets
`HTTP/1.1 200 OK`; all connections gone after TIME-WAIT. On the host
beerlang, a loopback interface that drops every 3rd to 7th frame still
delivers 100 KB intact (retransmissions and fast retransmits).

First version: ~6.6 ms per received segment in QEMU (from a pcap: slirp
had ~10 segments in flight, the guest was the bottleneck), almost all
in `(swap! tcb merge {...})`. beerlang's `merge` walks the whole first
map: 23 µs for 3 keys into the 38-key TCB, against 1.3 µs for `(apply
swap! tcb assoc kvs)`. With assoc (and unrolled `put-mac!`/`get-mac`)
a segment costs ~50 µs on the host without the checksum, ~1.8 ms in
QEMU. Next costs: the per-segment map from `parse` and ~20 TCB updates;
then RX by interrupt instead of a polling receiver.

### TCP/IP stack

Needed only for the frame interface. Options: lwIP in C behind natives
(proven, ~40k lines), or a small teaching stack in beerlang (ARP, IPv4,
ICMP, UDP, DHCP, then TCP) — slower, but readable and hackable like the
rest, which suits the teaching-machine goal. The plan is the beerlang
stack with its one per-byte hot path native (below). lwIP, if ever,
would sit behind the socket interface as one more offload "device", so
apps couldn't tell; it needs no flag.

### Measurements

`scripts/net-bench.beer` (2026-11-04): runs on the host beerlang and,
fed line by line through `scripts/qemu-drive.py`, on virt-riscv in QEMU
(`-O2`, TCG). Min of 3 runs; the three checksums agree.

| | host (Mac) | QEMU |
|---|---|---|
| empty loop iteration | 67 ns | 2.4 µs |
| native call (`bytes/u16be`) | 101 ns | 4.1 µs |
| checksum 1500 B, pure, `u16be` reads | 94 µs | 3.6 ms |
| checksum 1500 B, pure, `u32be` reads | 47 µs | 1.8 ms |
| checksum 1500 B, `beer.net.native/checksum` | – | 6.6 µs |
| checksum 20 B IP header, pure / native | 1.2 µs / – | 45 µs / 4.0 µs |
| parse 19 header fields → map | 3.6 µs | 108 µs |
| parse 19 header fields, no allocation | 0.9 µs | 32 µs |
| build a 19-field header | 1.5 µs | 49 µs |
| `bytes/copy!` 1460 B payload | 155 ns | 8.8 µs |
| channel put + take | 97 ns | 4.0 µs |
| `assoc` into a connection-state map | 322 ns | 9.4 µs |

QEMU runs the VM a steady ~36x slower than the host. Receiving one
full-size TCP segment in QEMU (both checksums, parse, copy, a channel
hand-off, three state updates; not counting the virtio-net driver):

- pure beerlang: ~2.0 ms, of which the checksum is 1.85 ms (90%) —
  ~500 packets/s, ~0.7 MB/s;
- native checksum: ~160 µs, now mostly the map parse (65%) — ~9 MB/s;
- native checksum, header fields read in place: ~85 µs — ~17 MB/s.

A 54-byte ACK costs ~240 µs pure, ~150 µs with the native: small packets
are bound by per-packet work, not bytes. So:

1. The checksum is the only primitive worth doing in C (270x per
   packet). Payload copies are already native (`copy!`).
2. The next cost is representation, not C: keep a packet as a ByteBuffer
   plus offsets with accessor fns (`(ip/src pkt)`) rather than parsing
   every header into a map (3.3x).

Latency is a separate matter: with a cooperative scheduler a polled RX
task adds up to its poll interval to every round trip; RX by interrupt
(`beer.mem/irq-wait!`) avoids that.

### Native primitives (`:native`)

The flag swaps primitives, not the stack: everything else stays
beerlang and editable. Each primitive keeps its pure version in the
source as the reference (and what the docs show):

```clojure
;; beer.net.checksum
(defn checksum-pure [buf off len] ...)
(defonce native? (atom (not (nil? (find-ns 'beer.net.native)))))
(defn checksum [buf off len init]
  (if @native? (beer.net.native/checksum buf off len init) (checksum-pure buf off len init)))
(defn use-native! [on?] (reset! native? on?))
```

- Done (`lib/checksum.beer`). `:net {:native true}` in
  `/etc/beeros.edn` (the default), `(beer.net.checksum/use-native! false)`
  at the REPL — like
  `beer.blk/use-native-driver!`. Unlike virtio-blk, where the beerlang
  driver is the boot default because DMA dominates, here the native is
  10x the throughput, so it's on unless switched off.
- A board without `beer.net.native` falls back to the pure version.
- Natives take `(buf off len)` over ByteBuffers, like the rest;
  `checksum` takes an optional `init` partial sum (the TCP/UDP
  pseudo-header). Anything else that turns out hot gets the same
  treatment: a native, a pure reference, the same flag.

## Order

1. ESP-AT over UART (gets the machine online with the least code).
2. virtio-net + a beerlang stack (ARP/ICMP/UDP first) under QEMU: done.
   Now the likely first step, since development happens in QEMU.
3. TCP in that stack: done. Then ESP-Hosted / on-board MACs on real hardware.

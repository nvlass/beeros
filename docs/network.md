# Networking

Status: design, plus one native (`beer.net.native/checksum`,
`kernel/net_natives.c`) and measurements of a beerlang stack's hot paths.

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
 :recv-frame! (fn [buf off] len-or-nil)}  ; nil = no frame waiting
```

Backends: virtio-net under QEMU (same virtqueue code as virtio-blk and
virtio-input), ESP32 running ESP-Hosted over SPI/SDIO (the ESP32 becomes a
Wi-Fi NIC), on-board MACs on generic boards.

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
(beer.reload/defonce native? (atom (some? (find-ns 'beer.net.native))))
(defn checksum [buf off len]
  (if @native? (beer.net.native/checksum buf off len) (checksum-pure buf off len)))
(defn use-native! [on?] (reset! native? on?))
```

- `:net {:native true}` in `/etc/beeros.edn` (the default),
  `(beer.net.checksum/use-native! false)` at the REPL — like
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
2. virtio-net + a beerlang stack (ARP/ICMP/UDP first) under QEMU. Now
   the likely first step, since development happens in QEMU.
3. TCP in that stack, then ESP-Hosted / on-board MACs on real hardware.

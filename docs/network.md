# Networking

Status: frame interface and virtio-net driver done (`lib/net.beer`,
`lib/virtio_net.beer`; ARP and ping to QEMU's slirp gateway work on
virt-riscv and virt-armv7); one native (`beer.net.native/checksum`);
measurements of a beerlang stack's hot paths. Stack: receiver tasks and
ARP (`lib/arp.beer`); IPv4 next.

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
- Polled, no interrupts: the stack's receive task calls `recv-frame!`.
  The device's interrupt is there (`irq-wait!`) when latency matters.

`scripts/net-smoke.beer` ARPs for 10.0.2.2 and sends ten ICMP echoes:
~430 µs round trip on both boards (mostly slirp's own time).

### Receiving and ARP

`beer.net` also holds what every protocol shares:

- **Addresses**: `(configure! "eth0" {:ip "10.0.2.15" :prefix 24
  :gateway "10.0.2.2"})`, stored as integers (`ip`, `ip->string`,
  `netmask`, `on-link?`). At boot `/etc/init.beer` applies `:net` from
  `/etc/beeros.edn` (QEMU's user network there) to the interfaces that
  exist and calls `start!`. DHCP later.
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
2. virtio-net (done) + a beerlang stack (ARP/ICMP/UDP first) under QEMU.
   Now the likely first step, since development happens in QEMU.
3. TCP in that stack, then ESP-Hosted / on-board MACs on real hardware.

# net(7)

## NAME

`net - network device, packet, route, and control-plane contracts`

Astia network interfaces are first-class `net` devices. They are not
filesystem nodes, do not inherit `fs::file`, and are never passed to
`fs::register_device` or exposed below `/dev`. A socket or future network
stack consumes the registry in `<astia/net.hpp>` directly.

## Public boundary

The C++ API in `<astia/net.hpp>` is the device boundary. `astia::net::netdev`
is a standalone typed network object with metadata, callback context, RX/TX ownership
paths, and generation state. `astia::net::registry` is the single network-device
registry. The typed C++ module contract supplies PCI match, probe, and remove
adapters; probe returns the `astia::net::netdev` constructed by the module.
Pointers are 64-bit, lengths are byte counts, and the page size is
`astia::mm::page_size` (4096 on the supported x86-64 target). Device register
access remains driver-specific; RTL8139 uses typed offsets and little-endian
accessors in its protocol header.

## Route selection

TCP and UDP ask `net::select_route()` for the egress link, source address and
next hop. Installed routes win - longest prefix first, then the lowest metric,
then the lowest interface index - and a route with a gateway makes neighbour
discovery resolve that gateway instead of the final destination; a route
without one is on-link. Reject and blackhole routes stop before discovery with
`-ENETUNREACH`. When no route matches, the stack keeps the historical fallback
of using the first link with an address of that family, so an interface whose
routing table has not been configured still sends on-link.

The table itself is published through `rcu::vector`: packet paths pin a
snapshot and never take the writer lock, while control-plane writers
clone-and-swap under the writer lock.

Family rules are not compiled into the core. Each protocol module registers a
`net::address_helper` for the families it owns (`ip::inet_address_helper` in
`ip.km` for IPv4): address width, the protocol id that carries the family, and
whether the all-ones and all-zero forms mean limited broadcast and wildcard.
Route lookup, `select_route()` and the netlink family translation ask the
registry, so a new family is a new module plus one registration rather than an
edit to the routing core.

The legacy `<net/if.h>` ioctls (`SIOCGIFADDR`, `SIOCSIFFLAGS`, ...) are not
part of the kernel: libc translates them into the netlink messages above.  The
kernel has one network control plane, and `struct ifreq` stays a userspace
ABI.

## Resolver

The libc stub resolver reads `/etc/resolv.yaml` first:

```yaml
servers:
  - 1.1.1.1
  - 1.0.0.1
```

When the file is absent or has no servers, legacy `/etc/resolv.conf`
`nameserver` lines are used (dhcpcd writes them when the root is writable).
With neither source the defaults are `1.1.1.1` and `1.0.0.1`.

`getaddrinfo()` and `gethostbyname()` resolve A records over UDP port 53: two
seconds per server, two passes over the list, CNAME chains and compressed
names handled.  `res_query()` and `dn_expand()` expose the same transport for
SSHFP and other record types.  AAAA records and TCP fallback for truncated
answers are not implemented yet.

## Packet ownership

An RX `packet_view` is borrowed. Its segments and recycle token are valid only
until the callback returns. Returning `defer` transfers the view to the
bounded deferred path; the process-context poll callback must not retain it
after returning. A full deferred queue drops the packet and recycles it.
Consumers needing a longer lifetime copy the segments into their own buffer.

A TX request transfers ownership only when submission returns zero. The
reclaim callback runs once, in process context, after completion, cancellation,
or reset. `-EAGAIN` means the bounded queue was full and ownership was not
transferred.

## Context rules

The RX immediate callback runs in IRQ context. It must not allocate, sleep,
take a blocking lock, enter the filesystem, invoke arbitrary stack code, or
retain a view. It may return `recycle`, `drop`, or `defer`. Deferred RX and TX
reclaim callbacks run from process context and may copy data or perform stack
work. IRQ handlers acknowledge hardware and enqueue records only; they never
run reclaim or deferred callbacks.

The RX path is a bounded lock-free SPSC queue: the interrupt producer is the
only producer and the deferred poller is the only consumer. TX submission is
a bounded lock-free MPSC queue, allowing producers on multiple CPUs, with a
single controller service consumer. Completion delivery uses a bounded SPSC
queue so IRQ code remains nonblocking. Queue exhaustion is reported as
`-EAGAIN` or causes RX drop/recycle according to the path.

## Lifetime and reset

Each accepted TX request is tagged with the current device generation. Reset
first masks/disables interrupts, drains pending and in-flight ownership with
`-ECANCELED`, advances the generation, and then reinitializes hardware.
Detach unregisters the net device, drains borrowed RX state, cancels TX, and
releases DMA only after no callback can observe the old generation. A stale
completion or request from an earlier generation is rejected.

## Discovery

Modules implement a typed `astia::hw::driver` and register it with
`astia::hw::drivers().register_driver(driver)`. PCI discovery invokes its
match and probe callbacks; a successful probe registers the module-owned
`astia::net::netdev` with the typed `astia::net::devices()` registry. Removal
unregisters that object before the driver context is destroyed. This path
uses the net registry only and has no device-file adapter.

## Control plane

`astia::net::control` is the single mutation and snapshot surface for live
interface state.  The kernel registers an `AF_NETLINK` datagram factory in the
generic `fs::socketer` table; `netctl` sends fixed Astia messages and receives
one reply per record from a dump.  Mutations require effective UID 0.  The
legacy `<net/if.h>` ioctls (`SIOCGIF*`/`SIOCSIF*`) are a libc compatibility
shim over those messages, not a kernel path: `ifconfig`-style clients keep
working without a second control plane.

Network devices name themselves through `netdev::set_name`, exactly like the
other `dev::device` objects.  The RTL8139 driver uses the typed shared
allocator `core::name::get_network<core::name::network::ethernet>()` (the same
counter mechanism as the `/dev/nvme%` and `/dev/vblk%` paths), and the registry
rejects a duplicate name.  `ifindex` is derived from the device's position in
the registry (one-based), not stored on the device, so it follows the live
table rather than a separate counter.  Protocol addresses carry a prefix
length; `link_up` remains the driver's carrier flag while `link_admin_up` is
the control-plane enable.  Ethernet transmit requires both.

`AF_UNIX` sockets use the same `fs::socketer` table as every other family;
the AIO socket path has no local-family special case.

RTL8139 currently provides the typed C++ ring/parser, bounded paths, reset and
cancel behavior, and QEMU device-creation smoke. It does not claim a TCP/IP
stack or a packet-delivery integration beyond the net subsystem callbacks.

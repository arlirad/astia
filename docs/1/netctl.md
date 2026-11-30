# netctl

`netctl` reads and changes live Astia network-interface state through the
kernel's `AF_NETLINK` control socket.  The socket carries Astia messages, not
Linux-netlink wire-compatible ones.

```text
netctl show
netctl link
netctl addr
netctl link set IF up|down
netctl link set IF mtu N
netctl addr set IF IP[/PREFIX]
netctl addr del IF IP[/PREFIX]
netctl addr gateway set IF GW
netctl addr gateway del IF
netctl route
netctl route show
netctl route add DST[/PREFIX] [via GW] dev IF [metric N]
netctl route del DST[/PREFIX] [via GW] dev IF [metric N]
```

`show` prints one line per interface with its addresses nested underneath
(`inet:` lines), the shape `ip addr` users expect.  An address with a default
gateway carries it as `via GW`:

```text
1:	eth0	ethernet	1500	admin-up,up	52:54:00:12:34:56
	inet:	192.168.0.77/24 via 192.168.0.1
```

`link` prints the interface lines only; `addr` prints the same nested tree.
`addr gateway set` stores one default gateway per protocol on the interface;
`addr gateway del` removes it.

`route` prints the routing table, one route per line:

```text
default via 192.168.0.1 dev eth0 metric 0
10.10.0.0/16 via 192.168.1.254 dev eth0 metric 0
192.168.0.0/24 dev eth0 metric 0 onlink
```

A destination without a prefix defaults to `/32`; `default` means `/0`.  The
lookup is longest-prefix first, then the lowest metric, then the lowest
interface index, and it is lock-free for packet paths: the table is published
as RCU snapshots and writers clone-and-swap.

Numeric arguments are range-checked before a request is built: `PREFIX` is
`0..32`, `metric` is `0..4294967295`, and `mtu` is `576..65535`.  A value
outside its range makes the command fail instead of being truncated.

Mutation requests require effective UID 0.  The kernel answers every request
with either an acknowledgement (`error == 0`) or an error message carrying the
negative errno.

## Message ABI

The shared layout lives in `<astia/api/netlink.h>`.  A request or reply starts
with `astia_nlmsghdr`; `length` covers the header and the fixed payload.
`GETLINK`/`GETADDR` start a dump, one reply per record, terminated by
`ASTIA_NLMSG_DONE`.  `SETLINK`/`SETADDR`/`DELADDR` are answered by
`ASTIA_NLMSG_ERROR`, where a zero error acknowledges the change.

`astia_nl_link` identifies an interface by `index` when non-zero, otherwise by
`name`.  `ASTIA_NL_LINK_CHANGE_ADMIN` and `ASTIA_NL_LINK_CHANGE_MTU` select the
fields changed by `SETLINK`.  `astia_nl_address` carries `family` (`AF_INET`),
`prefix`, `length`, and the address bytes; `SETADDR` replaces the interface's
addresses of that protocol.

## Legacy ioctls

The fixed `SIOCGIF*`/`SIOCSIF*` requests used by `ifconfig`-style clients are
a libc compatibility shim, not a kernel path: `ioctl()` translates the
`struct ifreq` into the `GETLINK`/`GETADDR`/`SETLINK`/`SETADDR` messages above.
Mutation ioctls require effective UID 0, checked by libc before the request is
sent.

## Interface names

Drivers name network devices the same way other devices are named: the
`rtl8139` driver uses the typed shared allocator
`core::name::get_network<core::name::network::ethernet>()`, the same counter
mechanism as `/dev/nvme%` and `/dev/vblk%`.  The registry rejects a duplicate
name.  `ifindex` is the device's one-based position in the live registry,
derived on demand rather than stored on the device.

# OpenSSH port

This document records the OpenSSH portable source pin, the package build, the
safe test configuration, and the acceptance tests.
The port is intentionally test-only: normal Astia images do not install
`sshd`, host keys, an `sshd` account, or `/etc/ssh`.

## Source pin

The reviewed source is OpenSSH portable 9.9p2 (`V_9_9_P2`), pinned by the
`astia-packages` recipe `recipes/openssh`:

```text
https://cdn.openbsd.org/pub/OpenBSD/OpenSSH/portable/openssh-9.9p2.tar.gz
sha256 91aadb603e08cc285eddf965e1199d02585fa94d994d6cae5b41e1721e215673
```

The release tarball carries the generated `configure` script; the build is out
of tree and no upstream file is edited.  The package version is `9.9.2` because
the package manager accepts numeric components only, while the recipe keeps the
upstream `9.9p2` spelling.

## Prerequisite status

The prerequisite surface has two levels.  A client-only build needs the INET
socket, address, resolver, select, terminal, and process surface; the server
adds interface headers, `syslog`, `chroot`, and the saved-set-ID calls.  The
package build compiles the full server, so a missing header or function fails
the build instead of producing a partial port; configure runs against the libc
package's sysroot, not the host's.

The INET/resolver headers and wrappers from #388 now exist for the client path
(`netinet/in.h`, `arpa/inet.h`, `netdb.h`, `AF_INET` sockaddr marshalling in
`bind`/`connect`/`sendto`/`recvfrom`), and #244 gained `setresuid`/`setresgid`
with saved IDs for `sshd`'s privilege drop.  The resolver returns numeric and
`/etc/hosts` results; DNS itself is still the follow-up tracked by #388.

| Prerequisite | Issue | Libc surface the package build uses |
| --- | --- | --- |
| TCP/IP transport and `AF_INET` sockets | #387 | `netinet/in.h`, `sockaddr_in`, `SCM_RIGHTS`, `sendmsg`/`recvmsg` (client and server) |
| Interface configuration header | #387/#388 | `net/if.h`, `ifreq`, `SIOCSIFADDR`, `SIOCSIFFLAGS` (server gate) |
| INET address and resolver APIs | #388 | `arpa/inet.h`, `netdb.h`, `inet_pton` (client and server) |
| `sendmsg` / `recvmsg` and `SCM_RIGHTS` | #389 | `sys/socket.h` declarations and `SCM_RIGHTS` (landed) |
| Kernel entropy | #390 | `getentropy` in `sys/random.h` (landed) |
| `syslog` | #391 | `syslog.h` and `syslog()` (server gate) |
| `chroot(2)` | #394 | `chroot()` in `unistd.h` (server gate) |
| Saved-set-ID credentials | #244 | `setresuid()`, `setresgid()` (server gate) |
| Authentication backend | #395 | key-only test image, no password/PAM backend |
| Crypto backend | #396 | `--without-openssl` internal crypto |

The `sshd` test init no longer programs the interface through ioctls: the
kernel `ip` module assigns the static guest address when the Ethernet link is
bound, and the ioctl attempt is reported as skipped.

AF_INET `connect` is asynchronous at the socket contract (`connect_async`), so
the TCP adapter can await ARP resolution and the handshake instead of guessing
a route.  The scatter list holds 128 segments (`ASTIA_IOV_MAX`), which keeps
large OpenSSH reads (256 KiB) inside the pin budget on a CoW-fragmented stack;
a read is never shortened by a byte cap.

The account/group parser fixes and the descriptor, signal, process, and
permission fixes tracked separately remain part of the runtime acceptance
criteria; the port cannot claim them complete.

## Build

OpenSSH is built and published by the `astia-packages` repository; this tree no
longer carries the portable source.  In an `astia-packages` checkout whose
`building.yaml` points at a built Astia tree:

```sh
tools/repo.py --build openssh     # fetch, build, verify and publish
```

The recipe links against the `libc` package's sysroot and produces the
package files:

```text
bin/ssh
bin/ssh-keygen
sbin/sshd
libexec/sshd-session
etc/ssh/sshd_config    (config file: kept on remove, not overwritten)
```

Installing it on a machine (`pkg -i openssh`) pulls `libc`; the QEMU tests
below install the published package into a throwaway root.  Set
`OPENSSH_PACKAGE_ROOT` to test an already installed root, and
`ASTIA_PKG_HOST`/`ASTIA_PKG_REPO` to choose the package manager and repository.

OpenSSH 9.9 moved the post-authentication server side into the
`sshd-session` helper, so the port installs it under `/usr/libexec` as part of
the server package.  `scp`, `sftp`, `ssh-agent`, and the PKCS#11/FIDO helpers
are not built in this milestone.

The exact configure invocation is recorded in the recipe (`recipes/openssh/build-openssh.sh` in `astia-packages`):

```text
--host=x86_64-unknown-elf --build=x86_64-pc-linux-gnu
--prefix=/usr --bindir=/usr/bin --sbindir=/usr/sbin
--libexecdir=/usr/libexec --sysconfdir=/etc/ssh
--with-privsep-user=sshd --with-privsep-path=/var/empty
--without-openssl --without-zlib --without-pam --without-shadow
--without-selinux --without-audit --without-libedit --without-kerberos5
--without-rpath
--disable-utmp --disable-utmpx --disable-wtmp --disable-wtmpx
--disable-lastlog --disable-libutil --disable-pututline --disable-pututxline
--disable-pkcs11 --disable-security-key --disable-etc-default-login
--disable-strip
```

Configure answers that would otherwise run host programs are supplied through
`config.site`; compilation uses the Astia cross libc headers, `crt0.o`, and
compiler builtins.  The binaries are dynamically linked against `libc.so` and
`/lib/ld.astia.so`, following the existing zsh and nano sysroot policy.

`--without-pam` is kept in the command line because the issue records it, but
OpenSSH 9.9 has no such configure option; configure prints an unrecognized
option warning and PAM remains off by default.

## Test image layout

`toolchain/package-openssh-initrd.sh BASE_INITRD OPENSSH_BUILD OUTPUT_INITRD`
adds the test-only layout:

```text
/usr/bin/ssh
/usr/bin/ssh-keygen
/usr/sbin/sshd
/usr/libexec/sshd-session
/etc/ssh/sshd_config
/etc/ssh/ssh_host_ed25519_key{,.pub}
/etc/ssh/test_client_key{,.pub}
/etc/ssh/authorized_keys
/etc/ssh/target      (optional host:port for the client test init)
/etc/passwd          (root, user, plus the locked sshd privsep account)
/etc/group           (root, users, plus the sshd privsep group)
/var/empty           root-owned, mode 0755
/run
/mod/*.km            (optional kernel modules supplied by the runner)
```

The initrd filesystem preserves the cpio permission bits for regular files,
so the host key stays mode 0600 and `sshd` accepts it.  The packaging script
does not require the server binaries when only the client is built.

The packaging script generates throwaway Ed25519 host and client keys in the
ignored build tree (`build/openssh/test` by default), or copies keys supplied
through `OPENSSH_HOST_KEY`, `OPENSSH_CLIENT_KEY`, and
`OPENSSH_AUTHORIZED_KEYS`.  Generated private keys are never tracked in the
source tree and must not be reused outside tests.  `OPENSSH_TEST_INIT` installs
the dedicated test init as `/sbin/init`, and `OPENSSH_SHELL_BINARY` supplies the
guest shell needed to execute commands over SSH.

The `sshd` account is locked (`!` password field), has uid/gid 74, and uses
`/var/empty` as its home directory.  The test image's `user` account (uid
1000) is the only account allowed to log in.

## Safe configuration

`recipes/openssh/config/etc/ssh/sshd_config` in `astia-packages` is the source
of truth installed as a package config file.  It enables key-only authentication and sets:

```text
AddressFamily inet
PasswordAuthentication no
KbdInteractiveAuthentication no
PubkeyAuthentication yes
AuthenticationMethods publickey
PermitRootLogin no
UsePAM no
UseDNS no
StrictModes yes
X11Forwarding no
AllowAgentForwarding no
AllowTcpForwarding no
AllowUsers user
```

`UsePAM` is logged as an unsupported option because the build has no PAM; the
resulting behaviour is PAM disabled.

The package installs `/etc/daemond/disabled/sshd.yaml`, so `daemonctl status`
lists `sshd` as disabled and `daemonctl enable sshd` starts it.  The manifest
also declares the locked `sshd` privilege-separation account, which the client
creates on install; a host key is still needed and the package does not create
one.  The normal Astia development images never install this file or start
`sshd` unless the unit is enabled.

## QEMU acceptance tests

Both tests use the RTL8139 device, QEMU user-mode networking, and a
host-forwarded loopback port:

```sh
ctest --test-dir build-tests -R '^openssh_sshd_qemu$' --output-on-failure
```

The tests require external test opt-in.  They install the published `openssh`
package (and `ld`) into a throwaway root, package it into the initrd, boot a
dedicated init that configures `eth0` for QEMU user networking
(`10.0.2.15/24`), runs `sshd -t`, and starts `sshd -D`.  The host then uses the
host's `ssh` binary with the generated test key.  The server test proves:

- a public-key command executes and the session exits cleanly;
- an unauthorized key is rejected;
- password authentication is rejected;
- root login is rejected.

A guest shell is required for command execution; the test installs the `zsh`
package next to `openssh` and `ld` and boots `/bin/zsh` from it.
`OPENSSH_SHELL_BINARY` overrides that path.  Without a shell the test skips
instead of claiming coverage.

The guest-side client path is exercised by `toolchain/openssh/run-qemu-lan.sh`
(two guests, manual).  The single-guest loopback variant
(`OPENSSH_QEMU_MODE=loopback`) also passes: the kernel delivers `connect()` to
an address owned by the guest itself (`127.0.0.1`), and the sshd test init
publishes a user-readable copy of the client key for the nested client.  It is
not registered with CTest yet - that needs a kernel pin carrying both the IPv4
loopback interface and the deferred-reinjection fix (`4471422a`) - so
`run-qemu.sh` keeps its `loopback` mode as a manual test.

`toolchain/openssh/run-qemu-lan.sh` is the network acceptance test for the
client milestone.  It boots two guests with the same kernel and module set:
the server runs `sshd` behind a host-forwarded TCP port, and the client runs
`/usr/bin/ssh` against the QEMU user-net gateway (`10.0.2.2` by default) with
the throwaway test key.  `OPENSSH_GUEST_NET` (for example
`192.168.0.0/24`) matches a non-default static guest address, and
`OPENSSH_MODULES` overrides the kernel module list.  The runner waits for
`openssh-sshd-init: ready`, performs a host-side preflight with the same key,
then requires the client log to contain the remote command output and
`openssh-ssh-init: ok`.

When the guest shell is unavailable the tests exit 77.  A booted image that fails to configure the interface, fails
`sshd -t`, or never accepts the test key exits non-zero with the serial log;
the runner has a bounded boot timeout and never waits indefinitely.

## Known limitations

- Key-only Ed25519 authentication; password, shadow, and PAM are out of scope
  until #395.
- Internal crypto only; OpenSSL, zlib, FIDO, and PKCS#11 are disabled until
  #396 selects a backend.
- IPv4 only.  The resolver handles numeric hosts and `/etc/hosts`; full DNS
  (A/AAAA, search domains, `/etc/resolv.conf`) remains #388.
- No `scp`, `sftp`, `ssh-agent`, agent forwarding, port forwarding, or X11
  forwarding in this milestone.
- The test configuration and host key are throwaway artifacts.  Production
  host-key provisioning and deployment hardening are follow-ups.
- The `sshd` privilege-separation path still depends on the open `chroot`,
  `SCM_RIGHTS`, saved-set-ID, and syslog issues; the port does not waive them.

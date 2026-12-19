# Astia Clang userspace toolchain

The toolchain file targets `x86_64-unknown-elf` and deliberately excludes the
host C library.  Clang's resource headers provide only compiler headers
(`stddef.h`, `stdint.h`, `stdarg.h`, ...); libc and the ABI headers come from
Astia.

## Build the libc sysroot

```sh
cmake -S libc -B /tmp/astia-clang-libc \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/toolchain/astia-x86_64-clang.cmake \
  -DASTIA_BUILD_TESTS=OFF \
  -DCMAKE_INSTALL_PREFIX=/tmp/astia-sysroot
cmake --build /tmp/astia-clang-libc
cmake --install /tmp/astia-clang-libc
```

The resulting sysroot contains:

- `include/` — Astia libc headers,
- `include/astia/api/` — kernel/userspace ABI headers,
- `lib/libastia_libc.a` — the freestanding C library.

The first userspace link still needs Astia's `crt0.S` and Clang's compiler
builtins archive.  This is intentional: startup code is an ABI component of
every freestanding userspace image, including zsh.

The current end-to-end smoke test automates the sysroot build and links the
existing libc integration image:

```sh
toolchain/build-init-libc.sh
```

## Initialize pinned userspace sources

The repository keeps clean upstream zsh, GNU nano, gnulib, ncurses, and
OpenSSH portable checkouts as pinned submodules. Initialize them after
cloning:

```sh
toolchain/init-userspace.sh
```

The current pins are zsh `zsh-5.9.2`
(`ddee3e7a751a4f03d5a1041fd44bb7af7bc0cebb`), nano `v8.6`
(`326e4146b2267d8683a8eb3333aa49c9023d0dbf`), gnulib
(`f05b5a23f6cef8833402a298d1576a0118912ac8`), ncurses `v6_6_20251230`
(`0096bd402c4a9c8f39bd7ed266e1b8920327e4d8`), and OpenSSH portable `V_9_9_P2`
(`d76b2675116617394cd355a3437b4963a562b64d`). To change a pin, check out a
reviewed upstream tag or commit in the submodule and record the gitlink in the
parent; never replace it with an unreviewed branch tip. Upstream source and
license files remain in the submodules and are not copied into Astia. If the
pinned nano git endpoint is unavailable, the initializer verifies the official
GNU nano 8.6 archive with SHA-256
`f7abfbf0eed5f573ab51bd77a458f32d82f9859c55e9689f819d96fe1437a619`.

The same initializer checks out curl `curl-8_23_0`
(`3163ec065643ba20709f190111f42c3e1fe95273`) and GNU wget `v1.25.0`
(`abb989138731341e5cfd285d272b24afb60fd1a9`) as pinned submodules. Their
build scripts run `autoreconf`/`bootstrap` in a build-tree copy, so the
submodules stay clean; wget reuses the pinned `user/gnulib` checkout. The
wget checkout is bounded to 60 seconds on the Savannah endpoint; if it fails,
the initializer retries the pinned tag from
`https://github.com/arlirad/wget.git` and rejects the result unless
`git rev-parse HEAD` equals the pin. `ASTIA_WGET_MIRROR`,
`ASTIA_WGET_PRIMARY_TIMEOUT`, and `ASTIA_WGET_MIRROR_TIMEOUT` override the
fallback URL and bounds. The fallback is covered by
`toolchain/tests/run-init-userspace-wget-fallback.sh`.

## Install the root CA bundle

TLS clients need a trust store at `/etc/ssl/certs/ca-certificates.crt`.  Astia
does not use the build host's bundle: `toolchain/fetch-ca-bundle.sh` downloads
the dated Mozilla CA extraction published by the curl project and verifies its
SHA-256 before installing it:

```sh
toolchain/fetch-ca-bundle.sh build/image/etc/ssl/certs/ca-certificates.crt
```

The pin is `cacert-2026-11-05.pem` with SHA-256
`427c064216761a1e72a8b30f0d954d08cb6e4435a82091fb865afd20c8497285`.
Downloads are cached in `build/userspace/cache` (override with
`ASTIA_USERSPACE_CACHE`); the output path defaults to
`build/ca-certificates/ca-certificates.crt`.  Refresh the date and digest
together when updating the trust store, and never point a build at the mutable
`https://curl.se/ca/cacert.pem` URL.

The `dev_initrd` target installs the same bundle at
`/etc/ssl/certs/ca-certificates.crt`, so the development image already has the
trust-store path in place; curl uses it as its default CA file.

## Build curl with TLS

`toolchain/build-curl.sh` configures curl with Mbed TLS and installs the
library into the same sysroot. `toolchain/build-mbedtls.sh` downloads the
pinned Mbed TLS `3.6.4` release archive, verifies its SHA-256
(`ec35b18a6c593cf98c3e30db8b98ff93e8940a8c4e690e66b41dfc011d678110`), and
cross-builds the static libraries out of tree:

```sh
toolchain/build-curl.sh
```

The configuration is freestanding: socket and timing helpers are disabled,
entropy comes from the kernel's `getentropy()`, and the millisecond clock used
by TLS 1.3 tickets comes from `clock_gettime(CLOCK_MONOTONIC)`. TLS 1.2 and
1.3 are both enabled. Downloads are cached in `build/userspace/cache`
(override with `ASTIA_USERSPACE_CACHE`); set `MBEDTLS_BUILD` to build in a
different directory. Refresh the version and digest together, and never track
a branch.

`dev_initrd` carries the result, so the development image has `curl` with
HTTPS support. GNU wget still builds with `--with-ssl=no`; it has no Mbed TLS
backend upstream.

The end-to-end test starts a host-side HTTPS server with a throwaway CA,
boots Astia with QEMU user networking, and checks that `curl` fetches the page
with the trusted CA and rejects the same server when handed a different CA:

```sh
ASTIA_CURL_BINARY=build/user/curl/output/curl \
ASTIA_KERNEL=build/kernel/src/astiakrn_runtime \
ASTIA_INITRD=build/kernel/tests/fixtures/boot_initrd.cpio \
ASTIA_MODULES_DIR=build/modules \
  toolchain/tls/run-curl-https.sh
```

The script exits 77 when its inputs were not built. It needs `openssl` to
generate the throwaway certificates and `bzip2` to unpack the Mbed TLS
archive. Test certificates use a fixed 2025-01-01 .. 2035-01-01 validity
window (deterministic, independent of the host clock) and cover the user-net
gateway address `10.0.2.2`.

## Build zsh

With the pinned checkout:

```sh
ZSH_SOURCE="$PWD/user/zsh" ZSH_BUILD="$PWD/build/user/zsh" \
  toolchain/build-zsh.sh
```

The ELF is written to `build/user/zsh/output/zsh`. To add it to an
existing initrd:

```sh
toolchain/package-zsh-initrd.sh \
  kernel/build-tests/tests/fixtures/boot_initrd.cpio \
  build/user/zsh/output/zsh \
  /tmp/astia-zsh-initrd.cpio
```

`build-zsh.sh` never edits the zsh checkout.  It supplies configure answers
through `config.site` and uses only the Astia sysroot and startup object.  In
particular, do not run the historical `patch-zsh-astia.sh` or
`patch-zsh-signals.py` helpers: they target an older zsh source layout and
their ASTIA branches bypass zsh's native fork handshake and signal wait
protocol.  Native zsh expects the libc/kernel `fork`, `waitpid`, `sigsuspend`,
process-group, and signal-restorer ABI directly.

## OpenSSH

OpenSSH is a package now, not an in-tree build.  `astia-packages` builds the
pinned portable release against the libc sysroot (`recipes/openssh`) and
publishes `ssh`, `sshd`, `sshd-session`, and `ssh-keygen`.  The QEMU acceptance
tests install that published package into a throwaway root and boot a dedicated
test initrd; see [`docs/openssh-port.md`](../docs/openssh-port.md).  Set
`OPENSSH_PACKAGE_ROOT` to test an already installed root instead of fetching
from the repository.

## Launch zsh in QEMU

From a fresh checkout, initialize the pinned sources, then launch:

```sh
toolchain/init-userspace.sh
./toolchain/run-zsh-qemu.sh
```

Every normal launch runs the incremental kernel preflight before building the
userspace image, so source changes cannot leave the default runtime stale.  It
builds the Astia libc/sysroot and native coreutils, and starts QEMU. The
default source is `user/zsh` and the default generated build cache is
`build/user/zsh`; both are outside the submodule. `ZSH_SOURCE` may name an
existing complete zsh checkout and `ZSH_BUILD` selects the reusable build
directory:

```sh
ZSH_SOURCE=/tmp/zsh ZSH_BUILD=/tmp/astia-zsh-build \
  ./toolchain/run-zsh-qemu.sh
```

The launcher never patches the zsh checkout. A source tree without generated
`configure` is copied to a private build staging directory before zsh's
bootstrap step. Configure results and compiler outputs are reused when inputs
are unchanged.

This is an interactive TTY launcher: run it directly from a terminal.  It
executes QEMU with `-serial stdio`, so stdin, stdout, and terminal signals are
connected directly to the zsh session.  Do not pipe it or redirect stdin; an
already-closed stdin makes the zsh session exit immediately.  Type `exit` to
leave zsh; QEMU remains the foreground process until it is stopped with
Ctrl-C.  `ASTIA_KERNEL` and `ASTIA_INITRD` override the default kernel
runtime and initrd paths independently.

The automated PTY checks remain available with the explicit harness opt-in:

```sh
ASTIA_ZSH_HARNESS=1 ./toolchain/run-zsh-qemu.sh
```

The default launcher never starts the PTY harness or requires Python.

For the GRUB/framebuffer-backed terminal, use the graphical sibling launcher:

```sh
./toolchain/run-zsh-vga-qemu.sh
```

It packages the same zsh/coreutils/initrd inputs into a Multiboot2 GRUB ISO,
opens zsh on `/dev/ttv0`, moves kernel diagnostics to the same framebuffer
terminal when it becomes available, and requires the runtime
`framebuffer: ready` marker. `ASTIA_VGA_FALLBACK=serial`
is an explicit UART-only fallback when the host bootloader does not emit a
framebuffer descriptor. The VGA smoke and capture workflow is documented in
[`docs/zsh-vga.md`](../docs/zsh-vga.md):

```sh
ASTIA_ZSH_VGA_HARNESS=1 ./toolchain/run-zsh-vga-qemu.sh
```

CLion users can configure the repository root with CMake and launch the
graphical session through the `astia_vga_qemu` target. The standalone launcher,
its smoke harness, and the CMake target all default to `-smp 2` and `-m 256M`;
configure `ASTIA_VGA_QEMU`, `ASTIA_VGA_MEMORY`,
`ASTIA_VGA_CPUS`, `ASTIA_VGA_NANO`, and the `ASTIA_VGA_*_BUILD`/`ASTIA_VGA_RUN`
paths as needed. The target invokes this launcher directly and does not
duplicate its QEMU command line.

To incrementally build the development initrd with zsh, nano, curl, wget,
libc, and coreutils without starting QEMU, build the `dev_initrd` CMake target.
It initializes the pinned zsh/nano/gnulib sources when needed, reuses the
existing userspace build caches, and writes the archive to
`<CMake binary dir>/dev-initrd/initrd.cpio` (by default). The expanded
manifest is in `<CMake binary dir>/dev-initrd/root`; the archive contains
`/sbin/init`, `/bin/zsh`, `/bin/nano`, `/bin/curl`, `/bin/wget`, coreutils,
and `/etc/zshenv`.
The image also carries `/etc/astia/dev-root`, which makes the kernel mount `/`
as a writable overlay over the immutable archive: writes, deletes and new
files land in a private tmpfs layer, so the development shell can edit its own
root without rebuilding the initrd.  See `docs/7/initrd.md` for the copy-up,
whiteout and size limits.  Images built without that marker (production and
test boot fixtures) keep the read-only root.
`ASTIA_DEV_INITRD_RUN` may select another dedicated, non-symlink directory
directly under the CMake binary directory; the target rejects build/source
directories and other unsafe locations before cleaning its staging tree.
The target depends only on the existing `astiakrn_runtime` and
`astia_boot_initrd` artifacts when those targets are available, not the full
kernel test-artifact aggregate.

For a CLion debug session, build `astiakrn_runtime` and `dev_initrd`, then run
QEMU with the kernel at `<CMake binary dir>/kernel/src/astiakrn_runtime` and
the initrd at `<CMake binary dir>/dev-initrd/initrd.cpio`. QEMU's built-in
debug stub and interactive serial console can be enabled with:

```sh
qemu-system-x86_64 -m 128M \
  -kernel cmake-build-debug/kernel/src/astiakrn_runtime \
  -initrd cmake-build-debug/dev-initrd/initrd.cpio \
  -serial stdio -display none -monitor none -no-reboot \
  -gdb tcp:127.0.0.1:1234 -S
```

In CLion, use a Remote Debug configuration with target `127.0.0.1:1234` and
the matching unstripped `astiakrn_runtime` as the symbol file. `-S` leaves
the guest stopped until the debugger connects; omit it to boot immediately.

Set `ASTIA_VGA_STRICT=1` with the harness to require the real 800x600 24-bit
BGR Multiboot2 descriptor and matching screenshot evidence.

For a clean rebuild of the kernel runtime/initrd, zsh build, and launcher work
directory, use the explicit clean mode:

```sh
ASTIA_CLEAN_BUILD=1 ./toolchain/run-zsh-qemu.sh
```

Clean mode regenerates compatible default kernel artifacts and builds an
unpatched zsh checkout before launching QEMU.  `ASTIA_KERNEL` and
`ASTIA_INITRD` remain selected when supplied; their files are not removed by a
normal launch, and are only replaced if clean mode explicitly removes their
containing build directory.  To reuse existing zsh and kernel artifacts while
still doing the normal incremental preflight, use:

```sh
ZSH_SOURCE=/tmp/zsh ZSH_BUILD=/tmp/astia-zsh-build \
ASTIA_KERNEL="$PWD/kernel/build-tests/src/astiakrn_runtime" \
ASTIA_INITRD="$PWD/kernel/build-tests/tests/fixtures/boot_initrd.cpio" \
  ./toolchain/run-zsh-qemu.sh
```

The previous launcher was not a clean build: it ran the kernel test only when
an artifact was missing, so an existing stale `astiakrn_runtime` could be
reused.

The launcher also builds the native Astia coreutils from `utils/coreutils/` and
places them in `/bin` (`cat`, `echo`, `env`, `false`, `head`, `pwd`, `true`,
`uname`, and `wc`).

Nano packaging is opt-in so normal zsh launches do not build it. Set
`ASTIA_NANO=1` to build the pinned port automatically in the reusable
`build/user/nano` cache and package it as `/bin/nano`:

```sh
ASTIA_NANO=1 ASTIA_ZSH_HARNESS=1 ./toolchain/run-zsh-qemu.sh
```

Use these overrides when a cache or prebuilt artifact is preferred:

```sh
ASTIA_NANO=1 ASTIA_NANO_BUILD=/tmp/astia-nano-build \
  ASTIA_ZSH_HARNESS=1 ./toolchain/run-zsh-qemu.sh
ASTIA_NANO_BINARY=/tmp/astia-nano-build/output/nano \
  ASTIA_ZSH_HARNESS=1 ./toolchain/run-zsh-qemu.sh
```

The launcher invokes `toolchain/build-nano.sh` with the Astia sysroot and
startup object; `ASTIA_NANO_BUILD` overrides the default cache directory and
`NANO_SOURCE` overrides the pinned checkout. The default generated source and
build trees are outside `user/nano`. The pinned git checkout contains
`autogen.sh` but not generated `configure`; the pinned `user/gnulib`
submodule supplies the exact bootstrap revision
`f05b5a23f6cef8833402a298d1576a0118912ac8`:

```sh
ASTIA_NANO=1 ASTIA_ZSH_HARNESS=1 ./toolchain/run-zsh-qemu.sh
```

Astia never clones or pulls bootstrap dependencies and never follows an
unpinned branch. A release tree with generated `configure` can instead be
supplied with `NANO_SOURCE`.

The launcher also provides a repeated nano/zsh terminal regression harness. It
runs `true`, then `nano passwd` and no-argument `nano`, exits each editor,
checks status 0 and prompt recovery, and rejects `bad tcgets` or `unknown
error` output:

```sh
ASTIA_NANO=1 ASTIA_NANO_HARNESS=1 ASTIA_NANO_ITERATIONS=3 \
  ASTIA_ZSH_HARNESS=1 ./toolchain/run-zsh-qemu.sh
```

For configure-based software, use the target as the host and do not let the
build system search the machine's native headers or libraries:

```sh
./configure --host=x86_64-unknown-elf \
  CC='clang --target=x86_64-unknown-elf' \
  CFLAGS='--sysroot=/tmp/astia-sysroot -ffreestanding -fno-builtin -mno-red-zone' \
  LDFLAGS='--sysroot=/tmp/astia-sysroot -nostdlib -static'
```

## Run the Open POSIX tests

The first conformance batch is sourced from LTP's external
`testcases/open_posix_testsuite` checkout. It is not copied into Astia and the
harness refuses modified or untracked source checkouts. Clone it outside this
repository, then build Astia libc and an unpatched zsh checkout:

```sh
git clone --depth=1 https://github.com/linux-test-project/ltp.git /tmp/ltp
toolchain/build-init-libc.sh
ZSH_SOURCE="$PWD/user/zsh" ZSH_BUILD="$PWD/build/user/zsh" \
  toolchain/build-zsh.sh
```

Run the initial process, signal, and file-sync batch under the Astia kernel
and QEMU:

```sh
POSIX_TEST_SOURCE=/tmp/ltp toolchain/run-posix-tests.sh
```

The initial batch is `fork/4-1`, `fork/9-1`, `kill/2-1`, `killpg/1-1`,
`fsync/4-1`, `fsync/5-1`, and `fsync/7-1`. The fsync cases cover a regular-file
write followed by `fsync` returning 0, `EBADF` for an invalid descriptor, and
`EINVAL` for a pipe. Run the complete direct `fsync` category with:

```sh
POSIX_TEST_SOURCE=/tmp/ltp toolchain/run-posix-tests.sh --category fsync
```

The `aio_fsync/5-1` case is not part of this batch: Astia's `OP_FSYNC`
completes synchronously, so the case keeps returning `PTS_UNTESTED` (rc 5) and
the harness keeps reporting it as a failure.

The fork tests cover process creation and the POSIX alarm reset rule;
`getpid/1-1` now builds with Astia's pthread mutex and cancellation
declarations. Its getpid semantics
dependencies `sysconf`, `mkstemp`, and `ftruncate` are implemented. Astia
reports its actual limits via `sysconf`: 64 open descriptors, 64 processes,
and 100 clock ticks per second. The complete direct `kill` category, including
the cases that exercise `perror`, now builds and passes. Select one test or all
direct C tests in one Open POSIX interface directory:

```sh
POSIX_TEST_SOURCE=/tmp/ltp toolchain/run-posix-tests.sh --test getpid/1-1
POSIX_TEST_SOURCE=/tmp/ltp toolchain/run-posix-tests.sh --category kill
POSIX_TEST_SOURCE=/tmp/ltp toolchain/run-posix-tests.sh --test kill/2-1
POSIX_TEST_SOURCE=/tmp/ltp toolchain/run-posix-tests.sh --category killpg
POSIX_TEST_SOURCE=/tmp/ltp toolchain/run-posix-tests.sh --test killpg/1-1
POSIX_TEST_SOURCE=/tmp/ltp toolchain/run-posix-tests.sh --list
```

The current pthread and unnamed semaphore support is active: all selected
compilable `pthread_sigmask` tests and the available process-private semaphore
cases pass against Astia. The external LTP `pthread_sigmask/15-1.c` source
omits `<pthread.h>` and is retained as a source compile blocker, not an Astia
failure. Named semaphores, process-shared semaphores, and `shm_open` remain
unsupported; their current LTP sources require unavailable declarations.
Realtime signal constants (`SIGRTMIN`/`SIGRTMAX`) and queued `sigqueue`
payloads remain unsupported, as do POSIX timers and message queues. The
`pthread_equal/2-1` stress test passes with Astia's pthread synchronization
behavior. Target-thread `pthread_kill` delivery, null-signal liveness checks,
per-thread masks, and `sigpending` are supported.

Astia's regular-file AIO read, write, cancellation, suspension, and list-I/O
cases are available. The remaining AIO blockers are `aio_fsync`, which is not
implemented, and residual socket AIO cancellation cases whose LTP expectations
or realtime signal sources do not match Astia yet. Socket-pair datagrams,
`socklen_t`, `getsockopt`, and `SO_SNDBUF` are implemented. The exact residual
source blockers and observed test defects are listed in
`toolchain/posix-expected-failures.txt`. In particular,
`pthread_spin_unlock/3-1` rejects the permitted `EPERM` result,
`pthread_cond_timedwait/2-3` unlocks a mutex from a non-owner after the owner
thread exits, and several 20-, 30-, and 100-thread cases exceed Astia's
current thread-resource limit.

`POSIX_TEST_BUILD` selects the work directory (default
`/tmp/astia-posix-tests`), and `POSIX_TEST_TIMEOUT` changes the QEMU timeout.
The work directory retains compile logs, the packaged initrd, and
`logs/qemu.log`. Each test emits `POSIX_TEST ... PASS`, `FAIL`, or
`UNSUPPORTED`; only PASS and UNSUPPORTED make the harness succeed. These are
Astia results from the cross-built binaries in QEMU, never host-POSIX results.

The suite's full conformance, functional, and stress trees are not yet
claimed. The exact first-batch scope and observed blockers are tracked in
`toolchain/posix-expected-failures.txt`; expand the batch only after building
and running a selected category against Astia.

The existing `libc_malloc_test` timeout is an unrelated verification gate and
is not changed by this harness.

## Run the noninteractive zsh regression

The regression runner does not require a TTY.  Build its inputs, then run it
with the explicit initrd path (the runner's QEMU stdin is never interactive):

```sh
kernel/scripts/test.sh kernel/build-tests
ZSH_SOURCE="$PWD/user/zsh" ZSH_BUILD="$PWD/build/user/zsh" \
  toolchain/build-zsh.sh
ASTIA_KERNEL="$PWD/kernel/build-tests/src/astiakrn_runtime" \
ASTIA_INITRD="$PWD/kernel/build-tests/tests/fixtures/boot_initrd.cpio" \
ZSH_BUILD="$PWD/build/user/zsh" toolchain/run-zsh-regression.sh
```

## Check every port builds

The CI build matrix only builds each port's bring-up image.  To build the
generic kernel (`astiakrn`) for every port from one tree:

```sh
toolchain/check-all-ports.sh            # every port, 4 at a time
toolchain/check-all-ports.sh i686 mips  # selected ports
```

It configures each port with its own toolchain file and
`ASTIA_<ARCH>_GENERIC=ON`, builds `astiakrn`, prints a `port -> OK/BROKEN`
table and exits 1 if any port is broken, with the log at
`build/check-all-ports/<port>.log` (scratch directory overridable with `-s`;
it is also used as `TMPDIR` because builds are large and `/tmp` is often
RAM-backed).  `-j` sets how many ports build concurrently and `-n` the ninja
jobs inside one port build.

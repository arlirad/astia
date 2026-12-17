<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 Arlirad -->

<p align="center">
  <img src="img/banner.png" alt="Astia banner" width="320px">
</p>

> A small, freestanding operating-system project for learning, experimentation,
> and systems programming on QEMU.

Astia is a hobby operating-system project with x86_64 and AArch64 QEMU
`virt` reference ports, additional architecture bring-up ports, asynchronous
I/O, and a QEMU-first development workflow.

- [Build the kernel](#build-and-run)
- [Run the interactive userspace](#userspace-and-qemu-workflows)
- [Read the documentation](#documentation)
- [Contribute](https://github.com/arlirad/astia/issues)
- [MIT license](LICENSE)

## What Astia is

Astia is a freestanding operating-system project. Its production target is
x86_64, with QEMU `virt` and `pc` platform selections, both loaded through the
x86/HVM (PVH) direct-boot ABI with `BOOT=virt`. It combines a C++20 kernel, a
native libc and ABI, loadable device modules, and small native userspace
programs. The other ports provide architecture-specific bring-up stages or
partial generic-graph progress; see
[`architecture(7)`](docs/7/architecture.md) for the current boundaries.

The project is under active development and is not a production-ready general
purpose operating system. x86_64 is the production port. The remaining ports
are supported bring-up configurations with the boundaries listed below.

## Supported architecture targets

The architecture roster is grouped by the ABI and review concerns shared by
the ports:

- **ARMv7-A** - The ARMv7 configuration is ARCH=armv7, PLATFORM=virt, BOOT=virt on QEMU virt/Cortex-A15. Its generic graph completes the init sequence and reaches /sbin/init; launching /init awaits an ARMv7 userland/initrd. The bring-up proof smoke passes. Allwinner A10/sun4i is unsupported.
- **aarch64** - `ARCH=aarch64`, `PLATFORM=virt`, `BOOT=virt`; reference 64-bit
  ARM port whose generic graph reaches `kmain_entry` and whose minimal
  ring-3 `/init` fixture passes. Full dev-initrd parity remains. See
  [`docs/aarch64-virt-boot.md`](docs/aarch64-virt-boot.md).
- **ppc32** - 32-bit big-endian PowerPC `ppce500`; the generic init sequence
  completes on the in-flight M2 branch, with `/sbin/init` not launched yet.
- **ppc64** - 64-bit big-endian PowerPC `pseries`; the generic graph completes
  all init steps, with userspace/initrd next. The owner document is
  `docs/ppc64-pseries-boot.md`.
- **riscv32** - 32-bit RISC-V `virt` early-boot bring-up is green; the
  in-flight generic graph reaches `init result=ok`, with `/sbin/init` not
  launched yet.
- **riscv64** - 64-bit RISC-V `virt` early boot is merged; the generic graph
  links and needs boot-info handoff before `kmain_entry`.
- **i686** - 32-bit x86 generic graph reaches its init sequence; an initrd is
  still needed to launch `/init`. The owner document is
  `docs/i686-pc-boot.md`.
- **x86_64** - 64-bit production target with `PLATFORM=virt` or `pc` and
  `BOOT=virt`; launches `/init`.
- **mips** - 32-bit MIPS generic init reaches heap, devfs/mod, `/dev`, proc,
  scheduler, and dynamic loading; the O32 initrd fixture is next before
  `/sbin/init`.
- **mips64** - 64-bit big-endian MIPS Malta early boot is merged; the generic
  graph has three ABI integration blockers before `kmain_entry`.
- **sparc** - 32-bit SPARC `sun4m`; the generic graph reaches `kmain_entry`,
  with mod/devfs and proc as current failures.
- **sparc64** - 64-bit big-endian SPARC `sun4u`; M0 early boot and the M1
  trap/MMU/window foundation are complete, while M2 generic-graph work has not
  started. The owner documents are `docs/sparc64-sun4u-boot.md` and
  `docs/sparc64-roadmap.md`.

The full cross-port layer and the 32-bit, 64-bit, and big-endian coordination
groups are documented in
[`docs/7/architecture.md`](docs/7/architecture.md).

## What Astia is not

Astia is not a complete POSIX implementation, a complete TCP/IP stack, or a
portable hardware platform. Several subsystems are intentionally bounded,
experimental, or still being integrated; see
[Current limitations and roadmap](#current-limitations-and-roadmap).

## Key features

- **Typed kernel core**: C++20, freestanding, no exceptions or RTTI, with
  memory management, processes, signals, TTYs, UNIX sockets, and asynchronous
  I/O.
- **VFS and filesystems**: initrd, devfs, tmpfs, and a loadable read-write
  ext2/ext3/ext4 module with journal replay, legacy indirect blocks, inline
  data, and regular-file and directory mutation.
- **Native userspace**: Astia libc, `init`, `daemond`, and a growing set of
  coreutils are cross-built without the host C library.
- **Typed loadable modules**: ET_REL modules use the public C++ registration
  contracts and generic device adapters.
- **Device and network foundations**: NVMe, VirtIO block, bounded RTL8139,
  Ethernet/IP/UDP/TCP protocol modules, USB/xHCI/HID, and a PS/2 keyboard.
- **Initrds**: raw `newc`/`crc` cpio archives and single-member gzip or zstd
  containers.
- **Boot paths**: x86_64 QEMU `virt`/`pc` through PVH, architecture-specific
  QEMU bring-up stages, and an opt-in UEFI (UKI) stub.
- **QEMU workflows**: interactive native zsh, optional GNU nano, boot tests,
  and hardware-driver fixtures.

## Project structure

The repository follows a layered kernel/userspace layout:

- `kernel/` (submodule [astiakrn](https://github.com/arlirad/astiakrn)):
  `src/` and `include/` hold the kernel implementation and public ABI.
- `kernel/modules/`: loadable drivers and protocol modules, including `ext4`, `eth`,
  `ip`, `udp`, `tcp`, `rtl8139`, `usb`, `ps2-keyboard`, `nvme`, `virtio-blk`,
  and the resident `devfs` namespace.
- `libc/` (submodule [astialibc](https://github.com/arlirad/astialibc)):
  freestanding libc headers, implementation, and host tests.
- `dl/` (submodule [astiadl](https://github.com/arlirad/astiadl)): the
  userspace dynamic linker `ld.astia.so`.
- `init/` (submodule [astiainit](https://github.com/arlirad/astiainit)) and
  `daemond/` (submodule [daemond](https://github.com/arlirad/daemond)): native
  init and service management.
- `utils/coreutils/` ([coreutils](https://github.com/arlirad/coreutils)) and
  `utils/sysutils/` ([sysutils](https://github.com/arlirad/sysutils)): portable
  userspace utilities and Astia-specific module tools.
- `user/`: pinned upstream source trees for zsh, nano, gnulib, ncurses,
  OpenSSH, curl, and wget.
- `frontend/` (submodule
  [astiaportal](https://github.com/arlirad/astiaportal)): Angular static project
  portal with a generated documentation browser.
- `pkg/` (submodule [pkg](https://github.com/arlirad/pkg)): sandboxed
  host-Linux command-line package-manager prototype and static repository
  format.
- `pkgsrv/` (submodule [pkgsrv](https://github.com/arlirad/pkgsrv)):
  framework-independent .NET package-service prototype for package
  registration, listing, and build requests. It is a separate service, not the
  `pkg/` host CLI.
- `toolchain/`: Clang sysroot, zsh/nano/OpenSSH builds, initrd packaging, and
  QEMU launchers.
- `docs/`: ABI, filesystem, synchronization, networking, and conformance notes.

## Build and run

Prerequisites include Git, CMake 3.20+, a C/C++ toolchain, Clang for
userspace, QEMU, Python 3 for helper scripts, and the archive tools used by
the test suite (`cpio`, `xxd`, `gzip`, and `zstd`). The components live in
pinned submodules: the kernel, libc, loader, init, daemond, the package
manager and service, the userspace utilities and the portal. The repository
also pins the zsh, nano, gnulib, ncurses, OpenSSH, curl, and wget sources used
by the userspace workflows. Initialize the components before any build:

```sh
toolchain/init-submodules.sh
```

`toolchain/init-userspace.sh` runs that step too and then initializes the
`user/*` upstream mirrors; a clone can also be made with
`git clone --recurse-submodules`.

## Component repositories

Each component is developed in its own repository and consumed here as a
pinned submodule.  Change a component with a pull request in its repository
(the CI there checks it out, overlays it on the current integration tree and
builds its targets); once it merges, move the pin here:

```sh
toolchain/bump-submodule.sh kernel            # origin/main of astiakrn
toolchain/bump-submodule.sh utils/sysutils v1.2.0
```

Commit the staged pin with a message naming the component change, so the
integration history says which component revisions a tree carries:

| path | repository |
|---|---|
| `kernel/` | [astiakrn](https://github.com/arlirad/astiakrn) |
| `libc/` | [astialibc](https://github.com/arlirad/astialibc) |
| `dl/` | [astiadl](https://github.com/arlirad/astiadl) |
| `init/` | [astiainit](https://github.com/arlirad/astiainit) |
| `daemond/` | [daemond](https://github.com/arlirad/daemond) |
| `pkg/` | [pkg](https://github.com/arlirad/pkg) |
| `pkgsrv/` | [pkgsrv](https://github.com/arlirad/pkgsrv) |
| `utils/coreutils/` | [coreutils](https://github.com/arlirad/coreutils) |
| `utils/sysutils/` | [sysutils](https://github.com/arlirad/sysutils) |
| `frontend/` | [astiaportal](https://github.com/arlirad/astiaportal) |

Build the supported kernel directly:

```sh
cmake -S kernel -B kernel/build \
  -DARCH=x86_64 -DPLATFORM=virt -DBOOT=virt
cmake --build kernel/build
```

The x86_64 platform selection accepts `PLATFORM=virt` or `PLATFORM=pc`; `BOOT`
remains `virt`.

Build the AArch64 `virt` reference target (see
`docs/aarch64-virt-boot.md`):

```sh
cmake -S kernel -B kernel/build/aarch64 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=kernel/cmake/toolchain-aarch64-virt.cmake \
  -DARCH=aarch64 -DPLATFORM=virt -DBOOT=virt
cmake --build kernel/build/aarch64 --target astiakrn
kernel/scripts/run-aarch64-virt-smoke.sh
```

Build the repository-level CMake project instead when working with an IDE or
the repository-level kernel project:

```sh
cmake -S . -B build -DARCH=x86_64 -DPLATFORM=virt -DBOOT=virt
cmake --build build
```

For CLion, open the repository root and use a CMake profile with the same
`ARCH`, `PLATFORM`, and `BOOT` cache values. The root project owns the kernel
subproject and exposes the compile database in the selected build directory.

Boot the kernel in QEMU with the supported launcher:

```sh
./kernel/scripts/run-qemu.sh
```

The launcher uses `-kernel`, `-serial stdio`, and no display. Stop the idle
kernel with `Ctrl-C`.

Build the opt-in UEFI (UKI) stub, which embeds the kernel and initrd in a
PE32+ EFI application, when `clang`, `lld-link`, and `llvm-objcopy` are
available:

```sh
cmake -S kernel -B kernel/build/uki \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang \
  -DARCH=x86_64 -DPLATFORM=virt -DBOOT=virt -DASTIA_BUILD_UKI=ON
cmake --build kernel/build/uki --target astia_uki
```

The stub is built with the host clang driver; configure a fresh build directory
with clang as the C and C++ compiler. The OVMF harness needs QEMU, OVMF
firmware, and `mtools`; see
[`kernel/src/efi/uki/run-qemu.sh`](kernel/src/efi/uki/run-qemu.sh).

For a direct graphical VGA session with a GDB remote, configure the
repository-level CMake project and build the CLion-friendly target:

```sh
cmake -S . -B build -DARCH=x86_64 -DPLATFORM=virt -DBOOT=virt
cmake --build build --target astia_direct_vga_gdb
```

The target builds `astiakrn` and a small `newc` initrd, then invokes QEMU
without a GRUB ISO using two CPUs, 256 MiB, `-vga std`, and `-gdb tcp::1234`.
QEMU starts paused (`-S`) so GDB can attach before the first instruction:

```sh
gdb build/direct-kernel/src/astiakrn
(gdb) target remote :1234
(gdb) break kmain
(gdb) continue
```

Pass `-DASTIA_DIRECT_GDB_PORT=4321` to the CMake configure command to change
the port. Pass `-DASTIA_DIRECT_GDB_MODE=attach` to let QEMU run immediately;
the launcher also accepts `--attach` and `--non-stop`. In GDB, use
`set non-stop on` when independently debugging vCPUs in non-stop mode.

PVH provides memory, modules, command line, and ACPI handoff data, but not a
Multiboot2 framebuffer tag. The direct target therefore does not invent a
framebuffer descriptor: it keeps the graphical QEMU VGA device visible while
using the serial console and the `boot ok` marker. The existing GRUB launcher
remains the framebuffer-backed path.

## Userspace and QEMU workflows

The complete interactive zsh workflow builds the kernel test artifacts, Astia
libc/sysroot, coreutils, and the pinned zsh submodule before launching QEMU.
Initialize the upstream submodules after cloning:

```sh
toolchain/init-userspace.sh
./toolchain/run-zsh-qemu.sh
```

Generated zsh and nano files are kept in the ignored `build/userspace` cache,
so unchanged upstream sources are not rebuilt from scratch. Override the source
or cache directories when needed:

```sh
ZSH_SOURCE=/tmp/zsh ZSH_BUILD=/tmp/astia-zsh-build \
  ./toolchain/run-zsh-qemu.sh
```

The launcher is interactive; do not pipe or redirect its standard input. Set
`ASTIA_ZSH_HARNESS=1` for the automated PTY checks. `ASTIA_CLEAN_BUILD=1`
forces a clean kernel, zsh, and launcher build.

The GRUB/framebuffer-backed zsh workflow is available separately as
`toolchain/run-zsh-vga-qemu.sh`; it requires a real Multiboot2 framebuffer and
uses `/dev/ttv0` for shell I/O. See [`docs/zsh-vga.md`](docs/zsh-vga.md) for
the graphical smoke harness and explicit UART fallback.

GNU nano is opt-in. The launcher builds the pinned nano submodule in the
reusable cache and adds it to the initrd as `/bin/nano`. If the pinned nano
submodule endpoint is unavailable, `toolchain/init-userspace.sh` verifies and
extracts the pinned GNU nano 8.6 archive instead:

```sh
ASTIA_NANO=1 ASTIA_ZSH_HARNESS=1 ./toolchain/run-zsh-qemu.sh
```

Run the repeated nano/zsh terminal regression with:

```sh
ASTIA_NANO=1 ASTIA_NANO_HARNESS=1 ASTIA_NANO_ITERATIONS=3 \
  ASTIA_ZSH_HARNESS=1 ./toolchain/run-zsh-qemu.sh
```

See [`toolchain/README.md`](toolchain/README.md) for sysroot construction,
non-interactive zsh regression, POSIX test selection, and build overrides.

## Storage modules

The module loader packages ET_REL objects into boot modules and invokes their
`module_main` entry point before PCI enumeration. Loaded modules remain
resident while registered devices reference their callbacks.

- **NVMe** (`kernel/modules/nvme`): discovers multiple namespaces, exposes stable
  paths such as `/dev/nvme0n1`, supports aligned asynchronous I/O, flush, MSI-X
  and polling fallback, and exercises controller reset recovery.
- **VirtIO block** (`kernel/modules/virtio-blk`): supports modern virtio-blk-pci,
  exposes `/dev/vblk0`, validates 512-byte geometry, and uses flush-backed
  writes. Devices without safe flush support are read-only.
- **ext4** (`kernel/modules/ext4`): provides the loadable read-write ext-family
  filesystem described under
  [Filesystems and initrds](#filesystems-and-initrds).

Run the deterministic QEMU fixtures independently:

```sh
kernel/modules/nvme/run-qemu.sh
kernel/modules/virtio-blk/run-qemu.sh
VIRTIO_BLK_READONLY=1 kernel/modules/virtio-blk/run-qemu.sh
```

Module implementation and ABI details are documented in
[`kernel/modules/README.md`](kernel/modules/README.md),
[`kernel/modules/nvme/README.md`](kernel/modules/nvme/README.md),
[`kernel/modules/virtio-blk/README.md`](kernel/modules/virtio-blk/README.md), and
[`kernel/modules/ext4/README.md`](kernel/modules/ext4/README.md).

## Network and USB foundations

The network subsystem exposes typed `netdev` objects and bounded ownership
paths for driver callbacks. Loadable Ethernet II (`eth`), IPv4/ICMP/ARP (`ip`),
UDP, and TCP modules sit on that boundary, and the UDP and TCP modules register
`AF_INET` `SOCK_DGRAM` and `SOCK_STREAM` socket factories. The RTL8139 module
provides the QEMU-tested Ethernet device. This is a bounded stack, not a
complete TCP/IP implementation: protocol and hardware coverage remain limited,
and there is no claim of general network conformance. See
[`docs/7/net.md`](docs/7/net.md).

The USB work is an experimental, bounded xHCI foundation with host tests and
opt-in QEMU smoke coverage. The HID boot-keyboard path enumerates a device,
sets boot protocol, polls its interrupt endpoint, and forwards decoded input to
the terminal. Android RNDIS and CDC-NCM tethering use USB bulk endpoints to
expose an Ethernet netdev to the existing network modules. It is not a general USB stack;
class-driver, hotplug, and hardware support remain incomplete. See
[`kernel/modules/usb/README.md`](kernel/modules/usb/README.md). The `ps2-keyboard` module owns
the first 8042 port and forwards decoded set-2 input to the terminal.

## Filesystems and initrds

The VFS currently includes initrd, devfs, tmpfs, and a loadable **read-write
ext2/ext3/ext4** implementation. The ext4 module supports regular-file and
directory reads and writes, journal replay, legacy indirect-block layouts, and
inline-data images; the first mutation de-inlines an inline inode. It opens the
block device read-write and falls back to read-only when the source or feature
set requires it. The ext4 fixture is generated separately with:

```sh
kernel/tests/make_ext4_fixture.sh
```

Production initrds may be raw `cpio` `newc` or `crc` archives, or one gzip or
zstd container wrapping such an archive. gzip supports one DEFLATE member with
validated CRC32/ISIZE; zstd supports one standard frame with a declared content
size and optional checksum. Concatenated members, dictionaries, skippable
frames, and trailing bytes are rejected.

## Testing

The C/C++ formatting workflow checks changed `.c`, `.cpp`, `.h`, and `.hpp`
files with the repository `.clang-format` configuration. Run a full-tree check
locally with a pinned formatter, for example:

```sh
python -m pip install clang-format==18.1.8
.github/scripts/check-format.sh
```

The workflow also enforces the repository statement, brace, declaration, and
namespace layout rules: a blank line before and
after every `if`, `for`, `while`, `switch`, `do`, `try`, or bare `{ ... }`
block that stands on its own line (a block-level `return` only needs a blank line before it, and an `if` checking the variable assigned directly above (`x`, `!x`, `x == nullptr`, `x != nullptr`, `x < 0`, …) is kept attached, with any blank line between them removed), and no
braces around single-statement `if`/`else` bodies. `for`, `while`, and `do`
bodies must always be braced, and when one branch of an `if`/`else if`/`else`
chain has to keep braces, every branch in the chain gets braces. Namespace
bodies have no blank line immediately after the opening brace or before the
closing brace, and a run of consecutive declarations or assignments is
separated from the statements around it. Function and method definitions are
separated from their neighbours by a blank line; declarations and prototypes
are exempt. `struct`, `class`, `enum`, and `union` definitions follow the same
rule; forward declarations are exempt. A statement block must not be followed
by a redundant `;`; type definitions keep their terminating semicolon. In C++
sources, `for (;;)` is rewritten as `while (true)`; C sources are left alone
because `true` is not defined there. A case label stays next to its statements,
and no blank line is kept on either side of a case/default label. Apply the fixes with:

```sh
.github/scripts/check-cpp-style.py --fix path/to/file.cpp
```

Without arguments the checker inspects files changed since the main merge base;
pass `--full-tree` to check every tracked C/C++ file. Run the pinned
`clang-format` afterwards to re-indent unbraced bodies.

Run the host-side kernel tests, module checks, fixture builds, and QEMU boot
tests through the kernel test launcher:

```sh
./kernel/scripts/test.sh kernel/build-tests
```

For a repository-level CTest build, use:

```sh
cmake -S . -B build-tests \
  -DARCH=x86_64 -DPLATFORM=virt -DBOOT=virt \
  -DASTIA_BUILD_TESTS=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

`ASTIA_BUILD_TESTS` defaults to `ON` for the repository-level CMake project,
so a fresh CLion CMake profile discovers the deterministic tests in the CTest
Application. External and interactive suites remain disabled unless their
explicit opt-in options are enabled; see [`docs/ctest.md`](docs/ctest.md).

The direct launcher smoke test checks the generated QEMU arguments, the GDB
endpoint, both paused and attach modes, and the expected serial boot marker.

The Open POSIX harness uses an external LTP checkout and only claims the
selected categories listed in [`toolchain/README.md`](toolchain/README.md).
It is not a claim of complete POSIX conformance.

CTest suite names, labels, external-test opt-ins, and the reference test count
are documented in [`docs/ctest.md`](docs/ctest.md).

## Current limitations and roadmap

- x86-64 `PLATFORM=virt` or `pc` with `BOOT=virt` is the supported production
  target. The other architecture targets are at the boundaries listed in
  [`docs/7/architecture.md`](docs/7/architecture.md); most are bounded
  early-boot stages without full userspace.
- ext4 is read-write, including journal replay, legacy indirect-block
  layouts, and inline-data images. xattrs, ACLs, encryption, case folding,
  fsck, external journals, and parallel journal transactions are unsupported.
  HTree lookup and insertion use the index, while enumeration remains a linear
  scan.
- Compressed initrds accept one gzip or zstd container only; concatenated
  streams, dictionaries, skippable frames, and trailing bytes are rejected.
- POSIX timers, message queues, and named/process-shared semaphores remain
  unsupported, while `shm_open` is backed by the in-memory shared-memory
  namespace. Realtime queued-signal payloads remain limited. `aio_fsync` is
  available but completes synchronously, so the LTP `aio_fsync/5-1` case stays
  untested. Some larger POSIX stress cases exceed current process/thread
  resource limits.
- The network layer is a bounded Ethernet/IPv4/ICMP/ARP/UDP/TCP stack with
  `AF_INET` datagram and stream sockets; it is not a complete TCP/IP stack.
- The USB xHCI/HID path is experimental and its hardware smoke coverage is
  opt-in and incomplete.
- The module ABI is being consolidated around typed C++ contracts. The
  C++ task-shaped `module_main` loader entry remains, but module headers and
  registration details are not a general source-compatibility promise; rebuild
  ET_REL modules with the matching kernel.

Near-term work is tracked in [`docs/7/ext4.md`](docs/7/ext4.md) and
[`kernel/README.md`](kernel/README.md): safe module-facing filesystem
ownership and mount APIs, broader architecture and platform policy providers,
and tighter process/AIO/mapping ownership boundaries.

## Documentation

- [Kernel guide](kernel/README.md)
- [Architecture and porting overview](docs/7/architecture.md)
- [Module ABI](docs/7/module.md)
- [Versioning](docs/7/versioning.md)
- [Signal semantics](docs/7/signals.md)
- [CTest suites](docs/ctest.md)
- [Toolchain and userspace](toolchain/README.md)
- [Userspace tool documentation](docs/1/)
- [Man-page documentation guide](tools/man/DOCUMENTING.md)

For changes, open an issue or pull request on
[GitHub](https://github.com/arlirad/astia). Please keep claims about
architectures, hardware, and conformance aligned with the limitations above.

## License and attributions

Astia project source and metadata are released under the MIT License.

- Copyright: Arlirad, 2026
- License: MIT (`SPDX-License-Identifier: MIT`)

The complete license text is in [`LICENSE`](LICENSE). Imported and generated
materials retain their own upstream license notices. The zsh, GNU nano,
gnulib, ncurses, OpenSSH, and LTP workflows use external source trees; their
upstream licenses and notices remain applicable. The vendored zstd and miniz
decoder sources vendored in the kernel repository keep their upstream
BSD and MIT licenses, reproduced in [`docs/NOTICE`](docs/NOTICE).

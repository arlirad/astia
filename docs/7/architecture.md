# architecture(7)

## NAME

`architecture - public subsystem and architecture include boundaries`

## PORT ROSTER

Astia currently coordinates twelve architecture ports:

| Port | Coordination group | Current boundary |
| --- | --- | --- |
| ARMv7-A (`ARCH=armv7`) | 32-bit | `ARCH=armv7`, `PLATFORM=virt`, `BOOT=virt` on QEMU virt/Cortex-A15; generic graph completes init and reaches `/sbin/init`; `/init` launch awaits ARMv7 userland/initrd. Bring-up proof smoke passes; Allwinner A10/sun4i unsupported |
| `aarch64` | 64-bit | Reference QEMU `virt` port; generic graph reaches `kmain_entry` and the minimal ring-3 `/init` fixture passes; full dev-initrd parity remains |
| `ppc32` | 32-bit, big-endian | Generic init sequence completes on the in-flight M2 branch; `/sbin/init` not launched |
| `ppc64` | 64-bit, big-endian | Generic graph completes all init steps; userspace/initrd next |
| `riscv32` | 32-bit | Early-boot bring-up green; in-flight generic graph reaches `init result=ok`, with `/sbin/init` not launched |
| `riscv64` | 64-bit | Early boot merged; generic graph links, with boot-info handoff needed before `kmain_entry` |
| `i686` | 32-bit | Generic graph reaches its init sequence; an initrd is still needed to launch `/init` |
| `x86_64` | 64-bit | Production port; launches `/init` |
| `mips` | 32-bit | Generic init reaches heap, devfs/mod, `/dev`, proc, scheduler, and dynamic loading; the O32 initrd fixture is next before `/sbin/init` |
| `mips64` | 64-bit, big-endian | Malta early boot is merged; the generic graph has three ABI integration blockers before `kmain_entry` |
| `sparc` | 32-bit | Generic graph reaches `kmain_entry`; mod/devfs and proc are the current failures |
| `sparc64` | 64-bit, big-endian | M0 early boot and M1 trap/MMU/window foundation are complete; M2 generic-graph work has not started |

The coordination groups describe shared ABI and review concerns.  The
32-bit group covers `armv7`, `ppc32`, `riscv32`, `i686`, `mips`, and `sparc`.
The 64-bit group covers `aarch64`, `ppc64`, `riscv64`, `x86_64`, `mips64`, and
`sparc64`.  `ppc32`, `ppc64`, and the relevant device-tree paths are also
reviewed as big-endian ports.  A port can move from early boot to the generic
graph and then to `/init`; the table records the current boundary rather than
future intent.

Per-port implementation details belong in the port documents.  The committed
AArch64 reference is documented in
`docs/aarch64-virt-boot.md`.  The i686,
PPC64, and SPARC64 owner documents are `docs/i686-pc-boot.md`,
`docs/ppc64-pseries-boot.md`, `docs/sparc64-sun4u-boot.md`, and
`docs/sparc64-roadmap.md` in their port branches and will become stable
integration links when those port documentation changes land.  The ARMv7,
PPC32, RISC-V, MIPS, and SPARC port documents are maintained by their port
owners as their bring-up work lands.

## SHARED PORTING LAYERS

Ports share a small set of machine-independent building blocks.  The shared
port skeleton, introduced in `f9729a73`, supplies the CMake and linker
composition that each port wrapper specializes with a target triple,
machine flags, and boot/platform names.  The bounded FDT core in
`kernel/src/boot/fdt.cpp` is used by ports with a device-tree handoff; each
platform visitor owns its address-cell, endian, and device-policy decisions.

The serial layer has two reusable hardware paths.  The NS16550 implementation
(`a5e70bfb`) handles the register-width, register-shift, and access-policy
variants used by several ports.  The PL011 path is the `hw_serial` platform
implementation used by the ARM `virt` stages.  A port document must state
which console path it uses and which firmware or device-tree property
selects it.

The `timer_source` contract separates a port's clock and interrupt mechanism
from generic timekeeping policy.  Early stages may prove a bounded timer
window locally; a port enters the generic graph only after it supplies the
timer, interrupt, context, memory, and platform contracts expected by that
graph.  `common.hpp` is the shared page-geometry chain.  Ports with a
different hardware page size select it through `ASTIA_PAGE_SIZE_OVERRIDE`
instead of duplicating generic page-policy definitions.

## TOOLCHAIN AND REVIEW POLICY

The default port toolchain is Clang 23 with `ld.lld`.  A port that needs a
backend unavailable in LLD uses the GNU cross tools under `tools/cross` and
documents the required target, linker, and version in its port document.
The compiler used to build a port and the pinned formatter used to review
the source are separate requirements: source checks use `clang-format
18.1.8` through the repository style script.

Port changes are reviewed in the port branch first, then integrated with the
shared ledger and the affected architecture group.  The merge gate covers
the focused port smoke test, the relevant host tests, formatting and style
checks, and the shared architecture-boundary checks.  Keep the port's
boot-stage and roadmap document with the port change, record shared-layer
changes in the ledger, and update this overview only when the documented
boundary has changed.

## FROM EARLY BOOT TO `/init`

Bring-up is staged:

1. Capture the firmware handoff and establish a port-owned stack and console.
2. Parse the platform description, establish the minimum memory policy, and
   prove interrupts and a timer with a bounded smoke test.
3. Implement the generic architecture contracts: page maps, context and CPU
   state, interrupt routing, timer source, platform facts, boot information,
   and panic reporting.
4. Link the generic kernel graph and run it far enough to identify the first
   failing init step.
5. Add the initrd handoff, userspace address-space and syscall path, ELF
   loading, and the ABI details needed to start `/init`.

The generic graph and userspace stages are intentionally separate acceptance
points.  An early-boot marker or a successful `kmain_entry` does not claim
that the port can launch userspace.  The owner document is authoritative for
the exact marker sequence, smoke command, and remaining architecture
contracts.

## PUBLIC SUBSYSTEM DEPENDENCY BOUNDARIES

The architecture check covers the small set of public namespaces that already
form a coherent dependency surface:

| Surface | Public headers | Current CMake target |
| --- | --- | --- |
| core | `astia/core/` | `core` |
| I/O contracts | `astia/io.hpp` | no separate target |
| hardware contracts | `astia/hw/` | `hw` |
| device contracts | `astia/dev/` | `dev` |
| filesystem contracts | `astia/fs.hpp` | `fs` |
| networking contracts | `astia/net.hpp` | `net` |

Other public headers currently live in `astia/api/`, `astia/arch/`,
`astia/boot/`, `astia/mm/`, `astia/proc/`, and the top-level ABI, utility, and
loader headers.  They remain outside this guard because their current layering
is broader than the contract above.

The check scans direct public `#include` edges and direct
`target_link_libraries` edges.  It deliberately ignores implementation
includes, foundation namespaces such as `mm`, `arch`, and `api`, and unrelated
targets.  It also ignores links inside one subsystem: those are implementation
details rather than subsystem dependencies.

The enforced contract is:

* `core` is lowest among the selected surfaces.
* reusable `io` contracts do not depend on hardware, devices, filesystems, or
  networking.
* `hw` does not depend on devices, filesystems, or networking.
* `net` does not depend on devices or filesystems.
* selected device and hardware targets do not depend on networking.
* selected public subsystem dependencies are acyclic.

`astia/dev/device_file.hpp` is an intentional exception.  It is the existing
VFS adapter under the device namespace and may include `astia/fs.hpp`.
Filesystem interfaces may depend on I/O and device interfaces as adapter work
is added; no reverse filesystem rule is imposed beyond the explicit rules
above.

The current main branch has layering debt outside this narrow guard:

* the `dev` target currently links `sys`;
* `arch_x86_64` currently links `dev`.
* Together with `sys` linking `arch_x86_64`, those edges form the broader
  implementation target cycle `arch_x86_64 -> dev -> sys -> arch_x86_64`.

Those edges are recorded here for follow-up rather than enforced as new
failures, since they are existing implementation layering and are not part of
the selected public contract.

## ARCHITECTURE INCLUDE BOUNDARIES

Architecture headers are split into two layers:

* the generic tree, `kernel/include/astia/arch/`, which is visible to all code;
* one overlay tree per port, such as `kernel/include/arch/x86_64/` and
  `kernel/include/arch/aarch64/`, which is placed before the generic include
  root by `kernel/CMakeLists.txt`.  The same overlay convention applies to
  the other ports in the roster.

The include order is overlay first, generic second.  A header with the same
`<astia/arch/...>` name in both trees therefore resolves to the selected
port's overlay; a header that only exists in the generic tree stays reachable.
Architecture-private headers also live under
`kernel/include/astia/arch/<arch>/`, and source-owned code lives under
`kernel/src/arch/<arch>/` and the `<arch>`-named boot and platform trees.

### Ownership

A file is owned by an architecture when any path component matches the
architecture name, starts with `<arch>-` or `<arch>_`, or ends with
`_<arch>`.  This is a path rule, not a filename heuristic:

* `include/arch/<arch>/**`, `include/astia/arch/<arch>/**`,
  `src/arch/<arch>/**`, `src/boot/<arch>-*/**`, `src/plat/<arch>-*/**`, and
  `src/test/selftest_<arch>.cpp` are owned by `<arch>`.
* Everything else under `include/` and `src/` is generic.

### Rules

* Generic code must not include `astia/arch/<arch>/*`, `arch/<arch>/*`, or a
  path containing `include/arch/`.
* Code owned by `<arch>` may include generic headers and its own architecture
  headers, but never the other architecture's headers.
* A file must not include itself or include the same resolved file twice.
* A relative include must not escape the kernel root.
* Every generic architecture header must compile standalone with the generic
  include root plus either overlay.  Every overlay header must compile
  standalone with its own compiler and overlay.
* The single textual exception is
  `include/astia/arch/user_layout.hpp`, which deliberately dispatches to
  `astia/arch/x86_64/user_layout.hpp` or
  `astia/arch/aarch64/user_layout.hpp`.  It is recorded with a reason in the
  test's allowlist.

The user-layout dispatch remains architecture-specific.  The compile matrix
records an explicit unsupported-policy diagnostic for ports whose userspace
layout is not implemented; it does not treat that case as a successful
header compile.

### Test

The test scans direct `#include` edges and compiles every header in
`include/astia/arch/**` and `include/arch/<arch>/**` with
`-std=c++20 -Wall -Wextra -Werror -pedantic -fsyntax-only`.  It also builds
textual fixtures for cross-architecture includes, self-includes, duplicate
includes, path escapes, and an allowed include; a compile fixture proves
overlay shadowing, and another proves a header that relies on a transitive
include fails standalone.

```sh
ctest --test-dir build-tests -R '^astia_arch_include_boundaries$' --output-on-failure
```

The AArch64 compiler requirement is the same one used by
`astia_target_configuration`: install `g++-aarch64-linux-gnu` or set
`ASTIA_AARCH64_VIRT_CXX_COMPILER`.  The test fails with that diagnostic rather
than skipping the AArch64 half of the matrix.

To express a new legitimate edge, add the source/target pair and reason to
`INCLUDE_ALLOWLIST` in `kernel/tests/arch_include_boundaries.py`; do not weaken
the rule.

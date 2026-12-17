# ppc64 QEMU pseries early boot stage

This document describes the bounded PPC64 bring-up target for
`ARCH=ppc64 PLATFORM=pseries BOOT=pseries`. It is deliberately a **stage**,
not a full kernel boot: the generic `kernel/src/kmain.cpp` graph assumes the
x86 device and process model, and the PPC64 port has no generic kernel graph
yet. The stage proves the SLOF handoff, the flattened device tree, a hash-MMU
identity map, the classic interrupt vector table and a bounded decrementer
window, then halts.

## Target and boundary

The target is selected through the normal kernel build:

```sh
cmake -S kernel -B build/ppc64-pseries -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=kernel/cmake/toolchain-ppc64-pseries.cmake \
  -DARCH=ppc64 -DPLATFORM=pseries -DBOOT=pseries \
  -DASTIA_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Debug
cmake --build build/ppc64-pseries --target astia_ppc64_bringup
```

`kernel/src/CMakeLists.txt` gives PPC64 its own composition: `lib`,
`arch/ppc64`, `plat/pseries` and `boot/pseries`, and returns before the generic
full-kernel target graph. The source layout stays
`src/{arch,plat,boot}/ppc64|pseries`.

The ppc64 toolchain file is a thin wrapper over
`kernel/cmake/toolchain-port-common.cmake`; it sets only the target triple,
CPU flags and endianness:

```cmake
set(ASTIA_PORT_ARCH ppc64)
set(ASTIA_PORT_TRIPLE powerpc64-unknown-linux-gnu)
set(ASTIA_PORT_MACHINE_FLAGS
        "-mbig-endian -mcpu=power8 -mabi=elfv2 -DASTIA_PAGE_SIZE_OVERRIDE=4096")
```

There is no GNU PPC cross compiler requirement: clang compiles for
`powerpc64-unknown-linux-gnu` and `ld.lld` links the big-endian ELF64 image.
`-mabi=elfv2` keeps function symbols direct, so assembly can call C++ without
ELFv1 `.opd` descriptors.

## SLOF handoff

SLOF enters a big-endian ELF64 client through its 32-bit client path. On
QEMU pseries the observed entry state is:

| Register | Meaning |
| --- | --- |
| `r3` / `r4` | initrd start / end (`0` when no initrd) |
| `r5` | Open Firmware client-interface entry |
| `r6` / `r7` | client-interface data |
| `r1` | client stack |

The processor starts in 32-bit mode (`MSR[SF]=0`), translation off and
interrupts disabled, so the first instructions must be legal 32-bit
PowerPC. `kernel/src/arch/ppc64/start.S` preserves the handoff registers,
enters 64-bit mode through the bridge (`sldi` plus `mtmsrd`), clears `.bss`,
sets the stage stack and TOC pointer and calls `astia_ppc64_early_main`.

A few handoff paths pass a device tree in `r3` instead of an initrd. The stage
accepts it only after FDT header validation (magic, sane totalsize, supported
version); otherwise it treats `r3` as initrd and fetches the tree through the
client interface with the `fdt-fetch` service:

```
r3 -> { service, nargs, nret, args... }   (32-bit big-endian cells)
service = "fdt-fetch", nargs = 2, nret = 1
args[0] = buffer, args[1] = length
```

The argument block is filled with `astia::core::be<u32>` stores; SLOF is a
32-bit firmware even when the client is 64-bit.

## Device tree interpretation

`kernel/src/boot/pseries/handoff.cpp` acquires the blob and
`kernel/src/boot/pseries/fdt.cpp` interprets it on top of the shared bounded
walker (`include/astia/boot/fdt.hpp`, `src/boot/fdt.cpp`). All DTB fields are
read big-endian, independent of the host byte order.

The pseries visitor collects:

- `/memory` `reg` ranges (`device_type = "memory"`), decoded with the
  inherited `#address-cells`/`#size-cells` (pseries root is `2/2`)
- `/chosen/stdout-path` (and the deprecated `linux,stdout-path`)
- `/vdevice/vty@...` (`compatible = "hvterm1"`) and NS16550-compatible serial
  nodes with their `reg`, `reg-shift` and `reg-io-width`
- `ibm,pft-size` from the CPU node (the hypervisor HPT size, `0x16` = 4 MiB
  on the 512 MiB smoke machine)
- `timebase-frequency` (`0x1e848000` = 512 MHz)
- the `/rtas` node

The console is resolved from `stdout-path`: the matching candidate wins, then
an hvterm node, then an NS16550 node. The PAPR virtual terminal is probed with
a zero-length `H_PUT_TERM_CHAR`; if the `/vdevice/vty` `reg` value is rejected
the stage falls back to terminal `0` (QEMU's documented early-debug hack).
No UART address is hard-coded.

## Hash-MMU identity map

PAPR runs the OS as a guest of the hypervisor. The hypervisor owns the hash
page table, so the stage does **not** write `SDR1` (`H_REGISTER_PROC_TBL` is
the PAPR takeover path and is not needed here). The map is built as:

1. Read the HPT shift from `ibm,pft-size` (fallback: QEMU's 1/128-of-RAM rule).
2. For each 4 KiB page in `[0, image_end)`, insert a supervisor RW HPTE with
   `H_ENTER` (opcode `0x08`), retrying the secondary hash on `H_PTEG_FULL`.
3. Load the ESID-0, 256 MiB SLB entry (`slbmte`) for the stage VSID.
4. Set `MSR[IR|DR]` with `mtmsrd` and `isync`.

The stage prints the mapped range, page count, HPT shift/size, hash mask and
VSID. It then proves translation with a **non-identity alias**: ESID
`0x10000000` is mapped onto the image page and the word read through the alias
must equal the word read at the source. In real mode the alias reads unrelated
RAM, so this check cannot pass by accident. The `mtmsrd` L=1 form only updates
`EE`/`RI`; the L=0 form is required to change `IR`/`DR`, and the stage reports
the MSR before and after.

When `LPCR[AIL]` is non-zero the interrupt vectors move to
`0xC000000000004000+offset` and are entered with translation on. The stage maps
that window (vector page to real `0x0`, image pages to their identity real
addresses) so the same installed handlers work for both AIL modes. The
current QEMU pseries `LPCR` has `AIL=0`, but the mapping is cheap and removes a
runtime mode guess.

## Classic interrupt vector table

PPC64 Book3S server has **no IVOR registers** - that is Book E / e500.
Interrupts enter a classic interrupt vector table at fixed offsets from `0x0`
(or `0xC0000000` with `MSR[IP]`, and the AIL relocation above). SLOF runs with
the real-mode table at `0x0`.

The stage saves and replaces the entries it owns:

| Offset | Vector | Handler |
| --- | --- | --- |
| `0x300` | data storage | fatal reporter |
| `0x400` | instruction storage | fatal reporter |
| `0x500` | external | fatal reporter |
| `0x700` | program | fatal reporter |
| `0x900` | decrementer | bounded tick handler |
| `0xc00` | system call | **left as SLOF's**, hypercalls still need it |

Each entry becomes a relative branch to a stub in the kernel image, and the
modified instructions are flushed with `dcbst`/`icbi`/`sync`/`isync`. The
stage prints the original word, the installed branch and the read-back value
for every entry. The fatal reporter records `SRR0`, `SRR1`, `DAR`, `DSISR` and
`MSR` and halts.

## Decrementer proof

The timer source is the PPC64 timebase (64-bit, free-running, shared with
timekeeping and RTAS - the stage does not own it), and the arm operation is
the per-CPU decrementer (`SPR 22`):

- interval = `timebase-frequency / 100` (10 ms, `0x4e2000` ticks at 512 MHz)
- budget = 5 ticks
- the handler re-arms `DEC` from the interval and counts each delivery
- on the final tick it writes the maximum positive `DEC` and clears `MSR[EE]`
  in the saved `SRR1`, so the return drops to the masked context
- `MSR[EE]` is set with the `mtmsrd` L=1 form, which only updates `EE`/`RI`

`DEC` is 32-bit on classic server processors, so the interval is kept below
`0x80000000` and the proof never relies on the POWER9+ large decrementer. The
stage prints the delivered count and the elapsed timebase; the smoke runner
requires exactly five ticks and an elapsed time between four and eight
intervals.

The interrupt handler runs with `MSR[IR|DR]` cleared by the interrupt entry
(the saved `SRR1` restores them on `rfid`). It saves the registers it clobbers
on the interrupted stack and does not touch `SPRG0`, which the firmware
hypercall path owns.

## Big-endian audit

The stage is big-endian, so:

- DTB header fields, tokens, lengths, name offsets and `reg` cells go through
  `astia::core::be<T>` - never native struct casts
- the OF client-interface argument block uses explicit big-endian 32-bit
  stores
- `H_PUT_TERM_CHAR` takes the character bytes in the most significant lanes of
  `r6`/`r7` (`char << 56` for the first byte); this was verified on QEMU pseries
- `astia::common.hpp` has a `__powerpc__` default of 4096 and the ppc64 build
  also sets `ASTIA_PAGE_SIZE_OVERRIDE=4096` explicitly. The hash-MMU code
  derives `base_page_size` from `astia::mm::page_size` with a 4 KiB static
  assertion: the pseries hash MMU supports 64 KiB large pages, but this stage
  inserts 4 KiB HPTEs only.

## Verification

Smoke runner (builds, checks the ELF header/entry, boots QEMU, asserts every
marker):

```sh
kernel/scripts/run-ppc64-pseries-smoke.sh
```

It uses `qemu-system-ppc64 -M pseries,kernel-addr=0 -m 512M -nographic`.
`kernel-addr=0` is important: QEMU translates ELF virtual addresses as
`(addr & 0x0fffffff) + kernel-addr`, and the default `kernel-addr` is
`0x400000`, which would relocate the image by 4 MiB. With `kernel-addr=0` the
linked `0x400000` addresses are the runtime addresses.

Expected marker sequence (abridged):

```
ASTIA PPC64 PSERIES BOOT: EARLY STAGE
dtb: source=of-client-interface
chosen: stdout-path=/vdevice/vty@71000000
console: kind=hvterm ...
htab: shift=0x00000016 size=0x0000000000400000
ASTIA PPC64 PSERIES BOOT: HANDOFF OK
ASTIA PPC64 PSERIES BOOT: MMU ON
ASTIA PPC64 PSERIES BOOT: TRANSLATION PROVEN
ASTIA PPC64 PSERIES BOOT: EXCEPTION VECTORS READY
ASTIA PPC64 PSERIES BOOT: TIMER ARMED
timer: delivered=0x00000005 ...
ASTIA PPC64 PSERIES BOOT: TIMER OK
ASTIA PPC64 PSERIES BOOT: HALT
```

The stage parks after `HALT`, so the QEMU timeout status (124) is expected;
the smoke runner accepts it and treats the marker assertions as the verdict.

## Roadmap toward init

- **M0 (this stage)**: bounded early boot - SLOF handoff, DTB, hvterm console,
  hash-MMU identity map, classic IVT, decrementer proof, halt.
- **M1**: generic-graph bring-up that reaches `kmain_entry` and spawns
  `/init`.
  - Sequence: `page_map` and context switching first, then the
    interrupt/syscall path, platform support last.
  - Migrate to the shared `timer_source` early (64-bit timebase counter,
    32-bit decrementer arm).
  - pseries has no ACPI (`rsdp = 0`); discovery stays device-tree/RTAS
    driven.
  - The initrd comes from the SLOF handoff registers `r3`/`r4`
    (start/end), validated against the DTB memory map.

## M2 status: user mode and init

The generic pseries kernel now reaches userspace, but `/init` is not yet
reaped. Current state on the `ppc64-m2` branch:

- The generic graph boots (`kmain_entry`), all init steps complete, and the
  heap is mapped through the hash-MMU page map.
- The resident devfs is linked into the kernel and run in the kernel TOC,
  because the ppc64 ET_REL loader cannot execute it reliably yet
  (astiakrn#422). Its namespace-scope polymorphic objects use aligned
  placement-new storage: the kernel never runs `.init_array` constructors.
- The initrd bounds come from the DTB `/chosen` (`linux,initrd-start/end`);
  the SLOF `r3`/`r4` registers are only a fallback.
- The user-mode foundation works: `EM_PPC64` ELF64 loading, a user context
  with the ELFv2 resume image, `sc` entry/return with the Astia ABI
  (`r0` number, `r3`-`r8` arguments, `r3` return, `CR0.SO` error), and
  decrementer interrupts delivered in user mode. `/init` is launched
  (`init launched pid=1`).
- Verified at the `rfid` into user mode: `SRR1 = 0x800000000000d030`
  (`SF|EE|PR|FP|ME|IR|DR`), user `r2 = 0`, SLB entries for the stack
  (index 30, VSID `0x2002c`) and image (index 31, VSID `0x2001c`), image HPTE
  `PP=1` read-only/executable and stack HPTE `PP=2` read/write, non-executable.
- Open: the first user fetch raises an Instruction Storage Interrupt
  (`vector=0x0400`, `SRR0=0x100000000`, `SRR1=0x800000004000d030`). Earlier
  Machine Checks were a secondary cascade: exceptions taken from problem
  state ran in real mode on the interrupted user `r1`/`r2`, which faulted at
  a non-existent physical stack address and through the user TOC; the fatal
  stubs now switch to a dedicated exception stack and load the kernel TOC.
- The ISI itself is a VSID mismatch, now measured at both ends:
  `address_space.translate(0x100000000)` searches with `want_v = 0x2001000`
  (segment VSID `0x2001`), and the HPTE group for that AVPN contains no
  matching entry; meanwhile the only non-kernel `activate()` recorded came
  from a *different* root (`0x9cc288`), which installed VSID `0x2001c` at SLB
  slot 31. Root tables inherit `slb_installed` from their parent, so a
  process map can be activated without its own segments being installed, and
  another address space's SLB slots then shadow it.
  Next fix: make activation install the segments of the map that will run
  (never inherit the installed flag for user-owned segments; verify the
  hardware entry before skipping), keeping kernel segments at low indices to
  avoid SLB multi-hit.
  Per PowerISA, an SLB miss raises the Instruction Segment Interrupt
  (`0x380`), while the observed `0x400` ISI means the SLB matched and the
  HPTE lookup failed - consistent with the measured VSID split.
  On pseries the MCE is intercepted by SLOF, so QEMU's SRR1 is only MSR bits
  (no ISA error-type field).

Additional ppc64 fixes in this phase: PAPR `H_PROTECT`/`H_REMOVE` argument
order (`R4` flags, `R5` HPTE index, `R6` value), a self-deadlock in
`page_map::translate` (parent walk under the non-recursive `global_lock`),
PPC64 relocation constants, and user SLB indices allocated below 32
(POWER9-class CPUs have 32 SLB entries).

## Known gaps

- **NS16550 exercise**: the shared header-only
  `include/astia/hw/uart16550.hpp` (ledger `a5e70bfb`) is adopted and the
  pseries console constructs the byte or 32-bit MMIO backend from the DTB
  `reg-shift`/`reg-io-width`, with `clock-frequency` feeding the baud divisor.
  QEMU pseries exposes no NS16550 node by default, so the fallback is compiled
  and resolved but not exercised by the smoke boot; hvterm remains the
  primary console.
- **Shared FDT `decode_reg`**: it rejects `#size-cells = 0`, which is exactly
  what `/vdevice` children (for example the vty `reg = <0x71000000>`) use.
  The pseries interpretation reads those address-only `reg` properties with
  `core::be` directly; a shared-walker delta for zero size cells would remove
  the local case.
- **Shared timer source**: the proposed
  `astia::arch::timer_source {frequency_hz, counter, arm, counter_is_64_bit}`
  needs `arm_bits`/`max_interval_ticks` as well: the ppc64 counter is 64-bit
  but `DEC` is 32-bit, so a single `counter_is_64_bit` flag cannot describe
  the arm range. The ppc64 code keeps the interval below `0x80000000`
  explicitly.
- **XICS**: external interrupts are installed as a fatal vector only. The
  XICS hcalls (`H_XIRR`, `H_CPPR`, `H_EOI`, `H_IPI`) are not driven yet and
  are kept separate from the decrementer source.
- SMP beyond the boot CPU, full libc-based userspace, signals, complete
  per-process isolation, console RX and the ET_REL module path remain open.
  The generic graph, scheduler, processes and a first userspace entry are
  now present.

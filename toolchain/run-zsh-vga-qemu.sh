#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
zsh_build=${ZSH_BUILD:-$root/build/user/zsh}
kernel_build=${ASTIA_KERNEL_BUILD:-$root/kernel/build-tests}
kernel=${ASTIA_KERNEL:-$kernel_build/src/astiakrn_runtime}
base_initrd=${ASTIA_INITRD:-$kernel_build/tests/fixtures/boot_initrd.cpio}
build_root=$(CDPATH='' cd -- "$kernel_build/.." && pwd)
ps2_module=${ASTIA_VGA_PS2_MODULE:-}
if [ -z "$ps2_module" ]; then
    # The top-level build keeps module artifacts beside its kernel subdir;
    # a standalone kernel/scripts/test.sh build keeps them inside itself.
    for candidate in \
        "$build_root/modules/ps2-keyboard/ps2-keyboard.km" \
        "$kernel_build/modules/ps2-keyboard/ps2-keyboard.km"; do
        if [ -f "$candidate" ]; then
            ps2_module=$candidate
            break
        fi
    done
fi
ps2_module=${ps2_module:-$build_root/modules/ps2-keyboard/ps2-keyboard.km}
work=${ASTIA_ZSH_VGA_RUN:-/tmp/astia-zsh-vga-run}
iso=${ASTIA_VGA_ISO:-$work/astia-zsh-vga.iso}
serial_log=${ASTIA_VGA_SERIAL_LOG:-$work/serial.log}
clean_build=${ASTIA_CLEAN_BUILD:-0}
harness=${ASTIA_ZSH_VGA_HARNESS:-${ASTIA_ZSH_HARNESS:-0}}
line_reader=${ASTIA_LINE_READER:-0}
nano_enabled=${ASTIA_NANO:-0}
fallback=${ASTIA_VGA_FALLBACK:-fail}
nano_iterations=${ASTIA_NANO_ITERATIONS:-3}
strict=${ASTIA_VGA_STRICT:-0}
display=${ASTIA_VGA_DISPLAY:-gtk}
cpus=${ASTIA_VGA_CPUS:-2}
memory=${ASTIA_VGA_MEMORY:-256M}
clang=${CLANG:-clang}
qemu=${QEMU:-qemu-system-x86_64}
cpio=${ASTIA_CPIO:-cpio}
grub_file=${GRUB_FILE:-grub-file}
grub_mkrescue=${GRUB_MKRESCUE:-grub-mkrescue}
target=x86_64-unknown-elf
resource_dir=$($clang --target=$target -print-resource-dir)
sysroot=$zsh_build/sysroot

case "$clean_build" in
    0|1) ;;
    *)
        echo "ASTIA_CLEAN_BUILD must be 0 or 1" >&2
        exit 2
        ;;
esac

case "$harness" in
    0|1) ;;
    *)
        echo "ASTIA_ZSH_VGA_HARNESS must be 0 or 1" >&2
        exit 2
        ;;
esac

case "$line_reader" in
    0|1) ;;
    *)
        echo "ASTIA_LINE_READER must be 0 or 1" >&2
        exit 2
        ;;
esac

case "$nano_enabled" in
    0|1) ;;
    *)
        echo "ASTIA_NANO must be 0 or 1" >&2
        exit 2
        ;;
esac

case "$nano_iterations" in
    ''|*[!0-9]*|0)
        echo "ASTIA_NANO_ITERATIONS must be a positive integer" >&2
        exit 2
        ;;
esac

case "$fallback" in
    fail|serial) ;;
    *)
        echo "ASTIA_VGA_FALLBACK must be fail or serial" >&2
        exit 2
        ;;
esac

case "$strict" in
    0|1) ;;
    *)
        echo "ASTIA_VGA_STRICT must be 0 or 1" >&2
        exit 2
        ;;
esac
case "$cpus" in
    ''|*[!0-9]*|0)
        echo "ASTIA_VGA_CPUS must be a positive integer" >&2
        exit 2
        ;;
esac
case "$memory" in
    '')
        echo "ASTIA_VGA_MEMORY must not be empty" >&2
        exit 2
        ;;
esac
if [ "$strict" = 1 ] && [ "$fallback" != fail ]; then
    echo "ASTIA_VGA_STRICT=1 requires ASTIA_VGA_FALLBACK=fail" >&2
    exit 2
fi

command -v "$qemu" >/dev/null 2>&1 || {
    echo "QEMU executable not found: $qemu" >&2
    exit 1
}
command -v "$cpio" >/dev/null 2>&1 || {
    echo "cpio executable not found: $cpio" >&2
    exit 1
}
command -v "$grub_file" >/dev/null 2>&1 || {
    echo "grub-file executable not found: $grub_file" >&2
    exit 1
}
command -v "$grub_mkrescue" >/dev/null 2>&1 || {
    echo "grub-mkrescue executable not found: $grub_mkrescue" >&2
    exit 1
}
command -v xorriso >/dev/null 2>&1 || {
    echo "xorriso executable not found" >&2
    exit 1
}

if [ "$clean_build" = 1 ]; then
    echo "Cleaning kernel, zsh, and VGA launcher build directories." >&2
    if [ -z "${ASTIA_TEST_BUILD:-}" ]; then
        rm -rf "$kernel_build"
    fi
    rm -rf "$zsh_build" "$work"
fi

echo "Running the incremental kernel preflight." >&2
if [ -z "${ASTIA_TEST_BUILD:-}" ]; then
    "$root/kernel/scripts/test.sh" "$kernel_build"
fi

mkdir -p "$zsh_build"
ASTIA_CROSS_BUILD="$zsh_build/astia" ASTIA_SYSROOT="$sysroot" CLANG="$clang" \
    "$root/toolchain/build-init-libc.sh"

if [ ! -x "$kernel" ]; then
    echo "Astia kernel runtime is missing or not executable: $kernel" >&2
    echo "build it with kernel/scripts/test.sh, or set ASTIA_KERNEL" >&2
    exit 1
fi
if [ ! -f "$base_initrd" ]; then
    echo "Astia initrd is missing: $base_initrd" >&2
    echo "build it with kernel/scripts/test.sh, or set ASTIA_INITRD" >&2
    exit 1
fi
if ! "$cpio" -it --quiet --no-absolute-filenames <"$base_initrd" >/dev/null 2>&1; then
    echo "Astia initrd is not a readable cpio archive: $base_initrd" >&2
    echo "rebuild it with kernel/scripts/test.sh, or set ASTIA_INITRD" >&2
    exit 1
fi

rm -rf "$work"
mkdir -p "$work/root/sbin" "$work/root/bin" "$work/root/etc" "$work/root/mod"

(cd "$work/root" && "$cpio" -id --quiet --no-absolute-filenames) <"$base_initrd"

# The interactive terminal needs a keyboard.  The serial fallback drives ttv0
# through the UART, so the module is optional there.
if [ -f "$ps2_module" ]; then
    cp "$ps2_module" "$work/root/mod/"
elif [ "$fallback" = fail ]; then
    echo "VGA initrd: PS/2 keyboard module not found: $ps2_module" >&2
    echo "build the ps2_keyboard_module target or set ASTIA_VGA_PS2_MODULE" >&2
    exit 1
fi

pkg_host=${ASTIA_PKG_HOST:-}
if [ -z "$pkg_host" ] && [ -n "${ASTIA_DEV_INITRD_BUILD_ROOT:-}" ]; then
    pkg_host=$ASTIA_DEV_INITRD_BUILD_ROOT/pkg/pkg_host
fi
if [ -z "$pkg_host" ] || [ ! -x "$pkg_host" ]; then
    echo "VGA initrd: a host package manager is required" >&2
    echo "set ASTIA_PKG_HOST or build the pkg_host target" >&2
    exit 1
fi
rm -f "$work/root/lib/libc.so" "$work/root/lib/ld.astia.so" \
    "$work/root/sbin/init" "$work/root/bin/zsh"

common_flags="--target=$target -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone"
include_flags="-nostdinc -isystem $resource_dir/include -isystem $sysroot/lib/include"
runner_source="$root/toolchain/ttv0-zsh-runner.c"
if [ "$fallback" = serial ]; then
    runner_source="$root/toolchain/zsh-runner.c"
fi

$clang $common_flags -fno-builtin $include_flags \
    -c -o "$work/runner.o" "$runner_source"
$clang $common_flags -fno-builtin $include_flags \
    -c -o "$work/line-reader.o" "$root/toolchain/line-reader.c"
$clang $common_flags -fno-builtin $include_flags \
    -c -o "$work/line-reader-runner.o" "$root/toolchain/line-reader-runner.c"
$clang $common_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/runner" "$zsh_build/astia/image/crt0.o" "$work/runner.o" \
    "$sysroot/lib/libastia_libc.a" "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"
$clang $common_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/line-reader" "$zsh_build/astia/image/crt0.o" "$work/line-reader.o" \
    "$sysroot/lib/libastia_libc.a" "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"
$clang $common_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/line-reader-runner" "$zsh_build/astia/image/crt0.o" \
    "$work/line-reader-runner.o" "$sysroot/lib/libastia_libc.a" \
    "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"
$clang $common_flags -fno-builtin $include_flags \
    -c -o "$work/ttv0-line-reader-runner.o" "$root/toolchain/ttv0-line-reader-runner.c"
$clang $common_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/ttv0-line-reader-runner" "$zsh_build/astia/image/crt0.o" \
    "$work/ttv0-line-reader-runner.o" "$sysroot/lib/libastia_libc.a" \
    "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"

if [ "$fallback" = serial ]; then
    cat >"$work/root/etc/zshenv" <<'EOF'
PS1='ASTIA_READY> '
EOF
else
    cat >"$work/root/etc/zshenv" <<'EOF'
PS1=$'\e[1;32mASTIA_VGA_READY>\e[0m '
EOF
fi
package_repo=${ASTIA_PKG_REPO:-https://raw.githubusercontent.com/arlirad/astia-packages/refs/heads/main/}
guest_repo=${ASTIA_PKG_REPO_GUEST:-}
if [ -z "$guest_repo" ]; then
    case "$package_repo" in
        file://*) guest_repo= ;;
        http://127.0.0.1:*) guest_repo="http://10.0.2.2:${package_repo#http://127.0.0.1:}" ;;
        http://localhost:*) guest_repo="http://10.0.2.2:${package_repo#http://localhost:}" ;;
        *) guest_repo=$package_repo ;;
    esac
fi
"$pkg_host" --root "$work/root" --arch x86_64 -s --repo "$package_repo"
"$pkg_host" --root "$work/root" -i astia || {
    echo "VGA initrd: cannot install the astia package group" >&2
    exit 1
}

# This image boots the kernel passed to QEMU and the tree's init, so drop the
# packaged copies and overlay the built runner.
for package in kernel init; do
    "$pkg_host" --root "$work/root" -r "$package" || {
        echo "VGA initrd: cannot remove packaged $package" >&2
        exit 1
    }
done

cp "$work/runner" "$work/root/sbin/init"
if [ "$line_reader" = 1 ]; then
    if [ "$fallback" = serial ]; then
        cp "$work/line-reader-runner" "$work/root/sbin/init"
    else
        cp "$work/ttv0-line-reader-runner" "$work/root/sbin/init"
    fi
fi
cp "$work/line-reader" "$work/root/bin/line-reader"

test -x "$work/root/sbin/init"
test -x "$work/root/bin/zsh"
test -f "$work/root/etc/zshenv"

# The resolver reads /etc/hosts; ship localhost so the guest can resolve it
# even when the libc fallback is not available.
cat >"$work/root/etc/hosts" <<'EOF'
127.0.0.1 localhost
::1 localhost
EOF
chmod 0644 "$work/root/etc/hosts"

if [ -n "${ASTIA_PKG_REPO:-}${ASTIA_PKG_REPO_GUEST:-}" ] && [ -n "$guest_repo" ]; then
    cat >"$work/root/etc/pkg.yaml" <<EOF
repos:
  - name: core-github
    url: ${guest_repo}
EOF
fi
(cd "$work/root" && find mod sbin bin etc lib .pkg -print |
    "$cpio" -o --format=newc --quiet) >"$work/initrd.cpio"
initrd=$("$root/toolchain/compress-initrd.sh" "$work/initrd.cpio")

rm -rf "$work/grub"
mkdir -p "$work/grub/boot/grub"
cp "$kernel" "$work/grub/boot/astiakrn"
cp "$initrd" "$work/grub/boot/initrd.cpio"
cat >"$work/grub/boot/grub/grub.cfg" <<'EOF'
set timeout=0
set default=0
set gfxmode=1024x768x32
set gfxpayload=keep
insmod all_video
insmod gfxterm
terminal_output gfxterm

menuentry 'Astia zsh VGA' {
    multiboot2 /boot/astiakrn
    module2 /boot/initrd.cpio
    boot
}
EOF
"$grub_file" --is-x86-multiboot2 "$kernel"
mkdir -p "$(dirname -- "$iso")"
"$grub_mkrescue" -o "$iso" "$work/grub" >/dev/null
test -s "$iso"

if [ "$fallback" = serial ]; then
    expected_framebuffer=unavailable
else
    expected_framebuffer=ready
fi

command -v python3 >/dev/null 2>&1 || {
    echo "python3 is required for the VGA launcher" >&2
    exit 1
}
if [ "$harness" = 1 ]; then
    echo "Starting Astia zsh VGA smoke harness." >&2
    set -- --smoke
else
    echo "Starting Astia zsh VGA session; the graphical window is the terminal." >&2
    set -- --interactive
fi
if [ "$strict" = 1 ]; then
    set -- "$@" --strict
fi
if [ "$line_reader" = 1 ]; then
    set -- "$@" --line-reader
fi
if [ "$fallback" = serial ]; then
    set -- "$@" --serial-shell
else
    set -- "$@" --keyboard
fi
if [ "$nano_enabled" = 1 ]; then
    set -- "$@" --nano --nano-iterations "$nano_iterations"
fi
if [ "$fallback" = serial ]; then
    set -- "$@" --kernel "$kernel" --initrd "$initrd"
fi
exec python3 "$root/toolchain/zsh-vga-harness.py" \
    --qemu "$qemu" --iso "$iso" --display "$display" \
    --cpus "$cpus" --memory "$memory" \
    --expected-framebuffer "$expected_framebuffer" --serial-log "$serial_log" \
    --trace "$work/vga.trace" "$@"

#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
zsh_build=${ZSH_BUILD:-$root/build/user/zsh}
kernel_build=${ASTIA_TEST_BUILD:-$root/kernel/build-tests}
kernel=${ASTIA_KERNEL:-$kernel_build/src/astiakrn_runtime}
base_initrd=${ASTIA_INITRD:-$kernel_build/tests/fixtures/boot_initrd.cpio}
work=${ASTIA_ZSH_RUN:-/tmp/astia-zsh-run}
clean_build=${ASTIA_CLEAN_BUILD:-0}
harness=${ASTIA_ZSH_HARNESS:-0}
line_reader=${ASTIA_LINE_READER:-0}
nano_harness=${ASTIA_NANO_HARNESS:-0}
nano_iterations=${ASTIA_NANO_ITERATIONS:-3}
build_only=${ASTIA_ZSH_BUILD_ONLY:-0}
clang=${CLANG:-clang}
qemu=${QEMU:-qemu-system-x86_64}
cpio=${ASTIA_CPIO:-cpio}
target=x86_64-unknown-elf
resource_dir=$("$clang" --target="$target" -print-resource-dir)
sysroot=$zsh_build/sysroot

case "$work" in
    ''|/)
        echo "ASTIA_ZSH_RUN must identify a dedicated working directory" >&2
        exit 2
        ;;
esac
work_base=$(basename -- "$work")
case "$work_base" in
    ''|.|..)
        echo "ASTIA_ZSH_RUN must identify a dedicated working directory" >&2
        exit 2
        ;;
esac
work_parent=$(CDPATH= cd -- "$(dirname -- "$work")" 2>/dev/null && pwd -P) || {
    echo "ASTIA_ZSH_RUN parent directory does not exist: $(dirname -- "$work")" >&2
    exit 2
}
work_path=$work_parent/$work_base
if [ -e "$work_path" ]; then
    if [ ! -d "$work_path" ]; then
        echo "ASTIA_ZSH_RUN is not a directory: $work_path" >&2
        exit 2
    fi
    work_path=$(CDPATH= cd -- "$work_path" && pwd -P)
    if [ -e "$work_path/.git" ] || [ -f "$work_path/CMakeCache.txt" ]; then
        echo "refusing to remove a protected work directory: $work_path" >&2
        exit 2
    fi
fi
dev_initrd_build_root=
if [ -n "${ASTIA_DEV_INITRD_RUN:-}" ]; then
    if [ -z "${ASTIA_DEV_INITRD_BUILD_ROOT:-}" ] ||
       [ ! -f "$ASTIA_DEV_INITRD_BUILD_ROOT/CMakeCache.txt" ]; then
        echo "ASTIA_DEV_INITRD_BUILD_ROOT must identify the configured CMake build directory" >&2
        exit 2
    fi
    dev_initrd_build_root=$(CDPATH= cd -- "$ASTIA_DEV_INITRD_BUILD_ROOT" && pwd -P)
    if [ "$work_path" != "$ASTIA_DEV_INITRD_RUN" ] ||
       [ "$work_parent" != "$dev_initrd_build_root" ]; then
        echo "ASTIA_ZSH_RUN does not match the validated ASTIA_DEV_INITRD_RUN" >&2
        exit 2
    fi
fi

# The userspace toolset is installed from the package repository, so the
# image needs a host package manager; there is no tree-built fallback.
pkg_host=${ASTIA_PKG_HOST:-}
if [ -z "$pkg_host" ] && [ -n "$dev_initrd_build_root" ]; then
    pkg_host=$dev_initrd_build_root/pkg/pkg_host
fi
if [ -z "$pkg_host" ] || [ ! -x "$pkg_host" ]; then
    echo "dev initrd: a host package manager is required" >&2
    echo "set ASTIA_PKG_HOST or build the pkg_host target" >&2
    exit 1
fi
case "$root/" in
    "$work_path/"*)
        echo "ASTIA_ZSH_RUN must not contain the source tree: $work_path" >&2
        exit 2
        ;;
esac
case "$work_path/" in
    "$root/"*)
        if [ -z "$dev_initrd_build_root" ]; then
            echo "ASTIA_ZSH_RUN must be outside the source tree: $work_path" >&2
            exit 2
        fi
        ;;
esac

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
        echo "ASTIA_ZSH_HARNESS must be 0 or 1" >&2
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

case "$nano_harness" in
    0|1) ;;
    *)
        echo "ASTIA_NANO_HARNESS must be 0 or 1" >&2
        exit 2
        ;;
esac

case "$nano_iterations" in
    ''|*[!0-9]*|0)
        echo "ASTIA_NANO_ITERATIONS must be a positive integer" >&2
        exit 2
        ;;
esac

case "$build_only" in
    0|1) ;;
    *)
        echo "ASTIA_ZSH_BUILD_ONLY must be 0 or 1" >&2
        exit 2
        ;;
esac

if [ "$build_only" = 0 ]; then
    command -v "$qemu" >/dev/null 2>&1 || {
        echo "QEMU executable not found: $qemu" >&2
        exit 1
    }
fi
command -v "$cpio" >/dev/null 2>&1 || {
    echo "cpio executable not found: $cpio" >&2
    exit 1
}

if [ "$clean_build" = 1 ]; then
    echo "Cleaning kernel, zsh, and launcher build directories." >&2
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

# The shell under test: only the interactive/PTY harnesses ask for a source
# build and swap it into the package-installed image.
if [ -n "${ZSH_SOURCE:-}" ]; then
    for source_file in \
        Src/main.c \
        Src/zsh.h \
        Config/version.mk \
        Makefile.in \
        configure.ac \
        Util/preconfig; do
        if [ ! -f "$ZSH_SOURCE/$source_file" ]; then
            echo "incomplete zsh source: missing $ZSH_SOURCE/$source_file" >&2
            exit 1
        fi
    done
    ZSH_SOURCE="$ZSH_SOURCE" ZSH_BUILD="$zsh_build" "$root/toolchain/build-zsh.sh"
fi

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

# The package repository owns the dynamic runtime: drop the fixture's copies
# so pkg installs its own instead of refusing the collision.
rm -f "$work/root/lib/libc.so" "$work/root/lib/ld.astia.so"

if [ -n "${ASTIA_DEV_INITRD_MODULES:-}" ]; then
    mkdir -p "$work/root/mod"
    old_ifs=$IFS
    IFS=';'
    for module in $ASTIA_DEV_INITRD_MODULES; do
        [ -n "$module" ] || continue
        cp "$module" "$work/root/mod/"
    done
    IFS=$old_ifs
fi

compile_flags() {
    "$clang" --target="$target" -ffreestanding -fno-pic -fno-pie \
        -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone "$@"
}

compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/include" \
    -c -o "$work/runner.o" "$root/toolchain/zsh-runner.c"
compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/include" \
    -c -o "$work/line-reader.o" "$root/toolchain/line-reader.c"
compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/include" \
    -c -o "$work/line-reader-runner.o" "$root/toolchain/line-reader-runner.c"
compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/include" \
    -c -o "$work/pty-test.o" "$root/toolchain/pty-test.c"
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/runner" "$zsh_build/astia/image/crt0.o" "$work/runner.o" \
    "$sysroot/lib/libastia_libc.a" "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/line-reader" "$zsh_build/astia/image/crt0.o" "$work/line-reader.o" \
    "$sysroot/lib/libastia_libc.a" "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/line-reader-runner" "$zsh_build/astia/image/crt0.o" \
    "$work/line-reader-runner.o" "$sysroot/lib/libastia_libc.a" \
    "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/pty-test" "$zsh_build/astia/image/crt0.o" "$work/pty-test.o" \
    "$sysroot/lib/libastia_libc.a" "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"

daemond_objects=
for daemond_source in daemond.c units.c stop.c reply.c; do
    daemond_object=$work/daemond-${daemond_source%.c}.o

    compile_flags -fno-builtin -nostdinc \
        -isystem "$resource_dir/include" -isystem "$sysroot/include" \
        -I "$root/daemond" \
        -c -o "$daemond_object" "$root/daemond/$daemond_source"
    daemond_objects="$daemond_objects $daemond_object"
done
# shellcheck disable=SC2086
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/daemond" "$zsh_build/astia/image/crt0.o" $daemond_objects \
    "$sysroot/lib/libastia_libc.a" "$resource_dir/lib/linux/libclang_rt.builtins-x86_64.a"


cp "$work/daemond" "$work/root/sbin/daemond"
cp "$work/runner" "$work/root/sbin/init"
if [ "$line_reader" = 1 ]; then
    cp "$work/line-reader-runner" "$work/root/sbin/init"
fi
cp "$work/line-reader" "$work/root/bin/line-reader"
cp "$work/pty-test" "$work/root/bin/pty-test"
# The userspace toolset comes from the package repository, delivered exactly
# as an installed system receives it.  The tree keeps the kernel, modules,
# init, daemond and the test fixtures.
package_repo=${ASTIA_PKG_REPO:-https://raw.githubusercontent.com/arlirad/astia-packages/refs/heads/main/}
"$pkg_host" --root "$work/root" --arch x86_64 -s --repo "$package_repo"
for package in ld libc coreutils sysutils netctl dhcpcd nano ncurses curl \
    wget zsh pkg libcurl mbedtls binutils; do
    "$pkg_host" --root "$work/root" -i "$package" || {
        echo "dev initrd: cannot install package $package" >&2
        exit 1
    }
done

if [ -n "${ZSH_SOURCE:-}" ]; then
    cp "$zsh_build/output/zsh" "$work/root/bin/zsh"
fi

for runtime in "$work/root/lib/libc.so" "$work/root/lib/ld.astia.so"; do
    if [ ! -f "$runtime" ]; then
        echo "dev initrd is missing the dynamic runtime: $runtime" >&2
        exit 1
    fi
done
mkdir -p "$work/root/etc/daemond"
# Mark this as the development initrd: the kernel mounts / as a writable
# overlay over the immutable archive when this file is present.
mkdir -p "$work/root/etc/astia"
printf 'astia dev root\n' >"$work/root/etc/astia/dev-root"
# /etc/pkg.yaml ships with the pkg package; a local repository overrides the
# URL so "pkg -s" keeps working without --repo.
if [ -n "${ASTIA_PKG_REPO:-}" ]; then
    cat >"$work/root/etc/pkg.yaml" <<EOF
repos:
  - name: core-github
    url: ${ASTIA_PKG_REPO}
EOF
fi

if [ -n "$dev_initrd_build_root" ]; then
    ASTIA_USERSPACE_CACHE=${ASTIA_USERSPACE_CACHE:-$dev_initrd_build_root/userspace/cache} \
        "$root/toolchain/fetch-ca-bundle.sh" \
        "$work/root/etc/ssl/certs/ca-certificates.crt"
fi
test -x "$work/root/sbin/init"
test -x "$work/root/sbin/daemond"
test -x "$work/root/bin/zsh"
test -f "$work/root/etc/zshenv"
test -f "$work/root/etc/pkg.yaml"
if command -v readelf >/dev/null 2>&1; then
    readelf -d "$work/root/bin/zsh" | grep -q 'NEEDED.*libc\.so' || {
        echo "dev initrd zsh is not linked against libc.so" >&2
        exit 1
    }
fi
# The image is a system with its own package database: ship .pkg so pkg list,
# remove and upgrades work inside the guest, and the headers the packages
# installed so the database matches what is on disk.
packed='mod sbin bin etc lib include .pkg'
(cd "$work/root" && find $packed -print |
    "$cpio" -o --format=newc --quiet) >"$work/initrd.cpio"
initrd=$("$root/toolchain/compress-initrd.sh" "$work/initrd.cpio")

if [ "$build_only" = 1 ]; then
    printf 'Astia zsh/nano initrd: %s\n' "$initrd"
    exit 0
fi

if [ "$harness" = 1 ]; then
    command -v python3 >/dev/null 2>&1 || {
        echo "python3 is required for the zsh PTY harness" >&2
        exit 1
    }
    echo "Starting Astia zsh PTY harness (ASTIA_ZSH_HARNESS=1)." >&2
    if [ "$nano_harness" = 1 ]; then
        exec python3 "$root/toolchain/zsh-pty-harness.py" \
            --qemu "$qemu" --kernel "$kernel" --initrd "$initrd" \
            --trace "$work/pty.trace" --nano --nano-iterations "$nano_iterations"
    fi
    exec python3 "$root/toolchain/zsh-pty-harness.py" \
        --qemu "$qemu" --kernel "$kernel" --initrd "$initrd" \
        --trace "$work/pty.trace"
fi

echo "Starting Astia zsh interactive session; type exit to stop QEMU." >&2
if [ ! -t 0 ]; then
    echo "run-zsh-qemu.sh: stdin is not a terminal; zsh will see a console hangup." >&2
    echo "Use a real terminal (ssh -t), -serial pty, or toolchain/zsh-pty-harness.py." >&2
fi
exec "$qemu" -m 128M -kernel "$kernel" -initrd "$initrd" \
    -device rtl8139,netdev=net0 -netdev user,id=net0 \
    -serial stdio -display none -monitor none -no-reboot

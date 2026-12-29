#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
zsh_build=${ZSH_BUILD:-$root/build/user/zsh}
kernel_build=${ASTIA_TEST_BUILD:-$root/kernel/build-tests}
kernel=${ASTIA_KERNEL:-$kernel_build/src/astiakrn_runtime}
base_initrd=${ASTIA_INITRD:-$kernel_build/tests/fixtures/boot_initrd.cpio}
work=${ASTIA_ZSH_RUN:-/tmp/astia-zsh-run}
clean_build=${ASTIA_CLEAN_BUILD:-0}
line_reader=${ASTIA_LINE_READER:-0}
build_only=${ASTIA_ZSH_BUILD_ONLY:-0}
clang=${CLANG:-clang}
arch=${ASTIA_ARCH:-x86_64}
case "$arch" in
    x86_64)
        target=x86_64-unknown-elf
        builtins_name=libclang_rt.builtins-x86_64.a
        arch_flags=-mno-red-zone
        image_base=0x40000000
        base_flag="-Wl,-Ttext-segment=$image_base"
        qemu_default=qemu-system-x86_64
        ;;
    aarch64)
        target=aarch64-unknown-elf
        builtins_name=libclang_rt.builtins-aarch64.a
        arch_flags="-mno-outline-atomics -mstrict-align"
        image_base=0x50000000
        # lld rejects -Ttext-segment; --image-base sets the same thing.
        base_flag="-Wl,--image-base=$image_base"
        qemu_default=qemu-system-aarch64
        ;;
    *)
        echo "run-zsh-qemu: unknown ASTIA_ARCH '$arch'" >&2
        exit 1
        ;;
esac
qemu=${QEMU:-$qemu_default}
cpio=${ASTIA_CPIO:-cpio}
resource_dir=$("$clang" --target="$target" -print-resource-dir)
builtins=$(find "$resource_dir" -name "$builtins_name" -print -quit)
if [ -z "$builtins" ] && [ "$arch" = aarch64 ]; then
    builtins=$(aarch64-linux-gnu-gcc -print-libgcc-file-name)
fi
if [ -z "$builtins" ]; then
    echo "run-zsh-qemu: clang compiler builtins not found below $resource_dir" >&2
    exit 1
fi
sysroot=$zsh_build/sysroot
# x86_64 starts the runner from the tree-built startup object; the aarch64
# packages carry crt0.o in the libc sysroot.
crt0=$zsh_build/astia/image/crt0.o
if [ "$arch" = aarch64 ]; then
    crt0=$sysroot/lib/crt0.o
fi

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

case "$line_reader" in
    0|1) ;;
    *)
        echo "ASTIA_LINE_READER must be 0 or 1" >&2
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
mkdir -p "$work/root/sbin" "$work/root/bin" "$work/root/etc" "$work/root/mod" \
    "$work/root/tmp" "$work/root/dev"

(cd "$work/root" && "$cpio" -id --quiet --no-absolute-filenames) <"$base_initrd"

# The package repository owns the dynamic runtime, startup objects and init:
# drop the fixture's copies so pkg installs and tracks its own instead of
# refusing the collision (`lib/crt0.o exists and is not managed by pkg`).
rm -f "$work/root/lib/libc.so" "$work/root/lib/ld.astia.so" "$work/root/sbin/init" \
      "$work/root/lib/crt0.o" "$work/root/lib/libstdc++.so.6" \
      "$work/root/lib/libgcc_s.so.1"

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
        -fno-stack-protector -fno-asynchronous-unwind-tables $arch_flags "$@"
}

compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" \
    -c -o "$work/runner.o" "$root/toolchain/zsh-runner.c"
compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" \
    -c -o "$work/line-reader.o" "$root/toolchain/line-reader.c"
compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" \
    -c -o "$work/line-reader-runner.o" "$root/toolchain/line-reader-runner.c"
compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" \
    -c -o "$work/pty-test.o" "$root/toolchain/pty-test.c"
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start $base_flag \
    -o "$work/runner" "$crt0" "$work/runner.o" \
    "$sysroot/lib/libastia_libc.a" "$builtins"
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start $base_flag \
    -o "$work/line-reader" "$crt0" "$work/line-reader.o" \
    "$sysroot/lib/libastia_libc.a" "$builtins"
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start $base_flag \
    -o "$work/line-reader-runner" "$crt0" \
    "$work/line-reader-runner.o" "$sysroot/lib/libastia_libc.a" \
    "$builtins"
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start $base_flag \
    -o "$work/pty-test" "$crt0" "$work/pty-test.o" \
    "$sysroot/lib/libastia_libc.a" "$builtins"

daemond_objects=
for daemond_source in daemond.c units.c stop.c reply.c; do
    compile_flags -fno-builtin -nostdinc \
        -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" \
        -I "$root/daemond" \
        -c -o "$work/daemond-${daemond_source%.c}.o" "$root/daemond/$daemond_source"
done

# Keep every object quoted: the clean-build test deliberately runs in a
# directory whose name contains a space.
compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start $base_flag \
    -o "$work/daemond" "$crt0" \
    "$work/daemond-daemond.o" "$work/daemond-units.o" \
    "$work/daemond-stop.o" "$work/daemond-reply.o" \
    "$sysroot/lib/libastia_libc.a" "$builtins"

for mountd_source in config.c mountd.c provider.c; do
    compile_flags -fno-builtin -nostdinc \
        -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" \
        -I "$root/mountd" -I "$root/utils/astiautils/include" \
        -c -o "$work/mountd-${mountd_source%.c}.o" "$root/mountd/$mountd_source"
done

compile_flags -fno-builtin -nostdinc \
    -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" \
    -I "$root/utils/astiautils/include" \
    -c -o "$work/mountd-yaml.o" "$root/utils/astiautils/src/yaml.c"

compile_flags -nostdlib -nostartfiles -nodefaultlibs -static -Wl,-no-pie \
    -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/mountd" "$zsh_build/astia/image/crt0.o" \
    "$work/mountd-config.o" "$work/mountd-mountd.o" "$work/mountd-provider.o" \
    "$work/mountd-yaml.o" \
    "$sysroot/lib/libastia_libc.a" "$builtins"

# devd is a normal dynamic user program: libastiautils is only shipped as a
# shared library, and the package set installs it at runtime.
for devd_source in devd.c match.c module.c netlink.c rules.c; do
    "$clang" --target="$target" -ffreestanding -fno-builtin -fPIE \
        -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone \
        -nostdinc -isystem "$resource_dir/include" \
        -isystem "$sysroot/lib/include" -isystem "$sysroot/include" \
        -I "$root/devd" -Wall -Wextra -Werror \
        -c -o "$work/devd-${devd_source%.c}.o" "$root/devd/$devd_source"
done

"$clang" --target="$target" -ffreestanding -fno-builtin -fPIE \
    -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone \
    -nostdlib -Wl,-Bdynamic -Wl,-pie -Wl,-e,_start \
    -Wl,--dynamic-linker=/lib/ld.astia.so -Wl,-rpath-link,"$sysroot/lib" \
    -o "$work/devd" "$zsh_build/astia/image/crt0.o" "$work"/devd-*.o \
    "$sysroot/lib/libc.so" -L"$sysroot/lib" -lastiautils \
    "$builtins"


# The userspace toolset comes from the package repository, delivered exactly
# as an installed system receives it.  The tree keeps the kernel, modules,
# init, daemond and the test fixtures.
package_repo=${ASTIA_PKG_REPO:-https://raw.githubusercontent.com/arlirad/astia-packages/refs/heads/main/}

# The image's own pkg must reach the same repository.  QEMU's user-mode network
# exposes the host as 10.0.2.2, so a repository served from the developer's
# loopback needs that address inside the guest.  ASTIA_PKG_REPO_GUEST overrides
# the derivation for other setups.
guest_repo=${ASTIA_PKG_REPO_GUEST:-}
if [ -z "$guest_repo" ]; then
    case "$package_repo" in
        file://*) guest_repo= ;;
        http://127.0.0.1:*) guest_repo="http://10.0.2.2:${package_repo#http://127.0.0.1:}" ;;
        http://localhost:*) guest_repo="http://10.0.2.2:${package_repo#http://localhost:}" ;;
        *) guest_repo=$package_repo ;;
    esac
fi

"$pkg_host" --root "$work/root" --arch "$arch" -s --repo "$package_repo"
"$pkg_host" --root "$work/root" --arch "$arch" -i astia || {
    echo "dev initrd: cannot install the astia package group" >&2
    exit 1
}

# Extra packages the dev image configures below: OpenSSH supplies the sshd
# unit and config.  Device modules are separate packages now; the dev image
# still needs the QEMU-friendly RTL8139 network stack and the NVMe driver that
# used to be copied from the build tree, and modrtl8139 pulls in modeth and
# the IP stack.
dev_packages="openssh"
if [ "$arch" = x86_64 ]; then
    dev_packages="$dev_packages modrtl8139 modnvme"
fi
for extra_package in $dev_packages; do
    "$pkg_host" --root "$work/root" --arch "$arch" -i "$extra_package" || {
        echo "dev initrd: cannot install $extra_package" >&2
        exit 1
    }
done

# This initrd boots the kernel passed to QEMU and the tree's init and daemond
# builds, so drop the packaged copies and overlay the tree files.  The state
# then describes exactly what the image contains.
for package in kernel init daemond; do
    "$pkg_host" --root "$work/root" --arch "$arch" -r "$package" || {
        echo "dev initrd: cannot remove packaged $package" >&2
        exit 1
    }
done

cp "$work/daemond" "$work/root/sbin/daemond"
cp "$work/runner" "$work/root/sbin/init"
if [ "$line_reader" = 1 ]; then
    cp "$work/line-reader-runner" "$work/root/sbin/init"
fi
cp "$work/line-reader" "$work/root/bin/line-reader"
cp "$work/pty-test" "$work/root/bin/pty-test"

for runtime in "$work/root/lib/libc.so" "$work/root/lib/ld.astia.so"; do
    if [ ! -f "$runtime" ]; then
        echo "dev initrd is missing the dynamic runtime: $runtime" >&2
        exit 1
    fi
done
mkdir -p "$work/root/etc/daemond" "$work/root/etc/mountd" "$work/root/root"
cat >"$work/root/etc/daemond/devd.yaml" <<'EOF'
description: Device module loader
exec: /sbin/devd
restart: on-failure
# The device modules appear asynchronously; units that need them order after
# this group and wait for the ready file devd creates once the initial
# device snapshot has been replayed.
ready-file: /run/devd.ready
provides:
  - devices
EOF
chmod 0700 "$work/root/root"
mkdir -p "$work/root/run/sshd"
chmod 0755 "$work/root/run" "$work/root/run/sshd"
# A stable machine id: libdbus otherwise generates one (with entropy) on the
# first system bus connection, which stalls early logins for seconds.
mkdir -p "$work/root/var/lib/dbus" "$work/root/etc"
printf 'b7f1c2d3e4a5968778695a4b3c2d1e0f\n' >"$work/root/var/lib/dbus/machine-id"
cp "$work/root/var/lib/dbus/machine-id" "$work/root/etc/machine-id"
chmod 0444 "$work/root/var/lib/dbus/machine-id" "$work/root/etc/machine-id"
# SSH: the host key and a dev authorized key are generated on the build host.
# The packaged unit ships disabled, so enable it here.
mkdir -p "$work/root/etc/ssh" "$work/root/var/empty"
chmod 0700 "$work/root/var/empty"
if [ ! -f "$work/root/etc/ssh/ssh_host_ed25519_key" ]; then
    ssh-keygen -q -t ed25519 -N '' -f "$work/root/etc/ssh/ssh_host_ed25519_key"
fi
chmod 0600 "$work/root/etc/ssh/ssh_host_ed25519_key"
if [ ! -f "$work/ssh-dev-key" ]; then
    ssh-keygen -q -t ed25519 -N '' -f "$work/ssh-dev-key"
fi
cp "$work/ssh-dev-key.pub" "$work/root/etc/ssh/authorized_keys"
chmod 0644 "$work/root/etc/ssh/authorized_keys"
echo "dev ssh key: $work/ssh-dev-key" >&2
# Dev image: allow root (password seeded by seed-root) and the user account.
sed -i -e 's/^PermitRootLogin no$/PermitRootLogin yes/' \
    -e 's/^AllowUsers .*$/AllowUsers root user/' \
    "$work/root/etc/ssh/sshd_config"
if [ -f "$work/root/etc/daemond/disabled/sshd.yaml" ]; then
    mv "$work/root/etc/daemond/disabled/sshd.yaml" "$work/root/etc/daemond/sshd.yaml"
fi
# Network consumers must not race the device modules: dhcpcd needs eth0 and
# sshd needs the socket stack, both of which appear with the device snapshot.
for unit in dhcpcd sshd; do
    unit_file="$work/root/etc/daemond/$unit.yaml"
    if [ -f "$unit_file" ] && ! grep -q '^after:' "$unit_file"; then
        printf 'after:\n  - devices\n' >>"$unit_file"
    fi
done
if ! grep -q '^sshd:' "$work/root/etc/passwd" 2>/dev/null; then
    echo 'sshd:x:74:74:sshd:/var/empty:/bin/false' >>"$work/root/etc/passwd"
    echo 'sshd:x:74:' >>"$work/root/etc/group"
fi
# Dev image convenience: set the root password to "root" once authd is up.
cat >"$work/root/bin/seed-root" <<'EOF'
#!/bin/sh
for i in 1 2 3 4 5; do
    # authd moved to /sbin; older images still install it in /bin.
    authd=/sbin/authd
    [ -x "$authd" ] || authd=/bin/authd
    printf 'root\nroot\n' | "$authd" --passwd root && exit 0
    spin=0
    while [ $spin -lt 200000 ]; do spin=$((spin + 1)); done
done
exit 1
EOF
chmod 0755 "$work/root/bin/seed-root"
cat >"$work/root/etc/daemond/seed-root.yaml" <<'EOF'
description: Set the root password in the dev image
exec: /bin/sh
args:
  - /bin/seed-root
restart: on-failure
restart-limit: 2
EOF
# PS/2 input announces no discoverable device, so devd cannot autoload it:
# the input set is loaded explicitly instead.
cat >"$work/root/etc/daemond/input.yaml" <<'EOF'
description: Static input modules
exec: /bin/modopen
args:
  - /mod/ps2.km
restart: on-failure
restart-limit: 2
EOF
# /tmp is mounted by mountd now, not by the kernel.  The directory ships in
# the archive; this entry gives it a tmpfs with the usual sticky mode.
cat >"$work/root/etc/mountd/00-tmp.yaml" <<'EOF'
description: volatile temporary files
type: tmpfs
target: /tmp
source: nodes=256
create: yes
mode: 1777
required: yes
EOF
# The resolver reads /etc/hosts; ship localhost so the guest can resolve it
# even when the libc fallback is not available.
cat >"$work/root/etc/hosts" <<'EOF'
127.0.0.1 localhost
::1 localhost
EOF
chmod 0644 "$work/root/etc/hosts"
# Mark this as the development initrd: the kernel mounts / as a writable
# overlay over the immutable archive when this file is present.
mkdir -p "$work/root/etc/astia"
printf 'astia dev root\n' >"$work/root/etc/astia/dev-root"
# /etc/pkg.yaml ships with the pkg package; a development repository overrides
# the URL so "pkg -s" keeps working inside the guest without --repo.
if [ -n "${ASTIA_PKG_REPO:-}${ASTIA_PKG_REPO_GUEST:-}" ] && [ -n "$guest_repo" ]; then
    cat >"$work/root/etc/pkg.yaml" <<EOF
repos:
  - name: core-github
    url: ${guest_repo}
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
packed='mod sbin bin etc lib tmp dev var .pkg'
(cd "$work/root" && find $packed -print |
    "$cpio" -o --format=newc --quiet) >"$work/initrd.cpio"
initrd=$("$root/toolchain/compress-initrd.sh" "$work/initrd.cpio")

if [ "$build_only" = 1 ]; then
    printf 'Astia zsh/nano initrd: %s\n' "$initrd"
    exit 0
fi

echo "Starting Astia zsh interactive session; type exit to stop QEMU." >&2
if [ ! -t 0 ]; then
    echo "run-zsh-qemu.sh: stdin is not a terminal; zsh will see a console hangup." >&2
    echo "Use a real terminal or -serial pty." >&2
fi
if [ "$arch" = aarch64 ]; then
    # Bare-metal ELF QEMU does not put the initrd in the generated DTB, so
    # dump QEMU's own DTB, declare the loader-placed initrd in /chosen and
    # boot with it (same flow as kernel/scripts/run-aarch64-generic-smoke.sh).
    initrd_address=0x48000000
    initrd_size=$(wc -c <"$initrd")
    initrd_end=$(printf '0x%x' $((initrd_address + initrd_size)))
    dtc_bin=${DTC:-dtc}
    "$qemu" \
        -machine "virt,secure=off,virtualization=off,gic-version=3,dumpdtb=$work/base.dtb" \
        -cpu cortex-a57 -m 256M -smp 1 -display none -monitor none -nic none
    "$dtc_bin" -I dtb -O dts -o "$work/base.dts" "$work/base.dtb" 2>/dev/null
    python3 - "$work/base.dts" "$initrd_address" "$initrd_end" <<'PY'
import sys
from pathlib import Path

path, start, end = sys.argv[1], sys.argv[2], sys.argv[3]
text = Path(path).read_text()
at = text.find("chosen {")
if at < 0:
    raise SystemExit("QEMU DTB has no /chosen node")
at = text.find("\n", at) + 1
props = (
    f"\t\tlinux,initrd-start = <0x0 {start}>;\n"
    f"\t\tlinux,initrd-end = <0x0 {end}>;\n"
)
Path(path).write_text(text[:at] + props + text[at:])
PY
    "$dtc_bin" -I dts -O dtb -o "$work/initrd.dtb" "$work/base.dts" >/dev/null 2>&1
    exec "$qemu" \
        -machine virt,secure=off,virtualization=off,gic-version=3 \
        -cpu cortex-a57 -m 256M -smp 1 \
        -display none -monitor none -serial stdio -no-reboot -nic none \
        -kernel "$kernel" -dtb "$work/initrd.dtb" \
        -device "loader,file=$initrd,addr=$initrd_address,force-raw=on"
fi
exec "$qemu" -m 128M -kernel "$kernel" -initrd "$initrd" \
    -device rtl8139,netdev=net0 -netdev user,id=net0 \
    -serial stdio -display none -monitor none -no-reboot

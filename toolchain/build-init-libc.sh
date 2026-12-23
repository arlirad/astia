#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=${ASTIA_CROSS_BUILD:-/tmp/astia-clang-init-libc}
canonical_path() {
    case "$1" in
        /*) path=$1 ;;
        *) path=$PWD/$1 ;;
    esac
    if [ -d "$path" ]; then
        CDPATH= cd -- "$path" && pwd
        return
    else
        mkdir -p "$(dirname -- "$path")"
    fi
    path_dir=$(CDPATH= cd -- "$(dirname -- "$path")" && pwd)
    printf '%s/%s\n' "$path_dir" "$(basename -- "$path")"
}
mkdir -p "$build"
build=$(canonical_path "$build")
if [ "${ASTIA_SYSROOT+x}" = x ]; then
    sysroot=$ASTIA_SYSROOT
    external_sysroot=1
else
    sysroot=$build/sysroot
    external_sysroot=0
fi
mkdir -p "$sysroot"
sysroot=$(canonical_path "$sysroot")
arch=${ASTIA_ARCH:-x86_64}
case "$arch" in
    x86_64)
        target=x86_64-unknown-elf
        builtins_name=libclang_rt.builtins-x86_64.a
        toolchain=astia-x86_64-clang.cmake
        arch_flags=-mno-red-zone
        ;;
    aarch64)
        target=aarch64-unknown-elf
        builtins_name=libclang_rt.builtins-aarch64.a
        toolchain=astia-aarch64-clang.cmake
        arch_flags="-mno-outline-atomics -mstrict-align"
        ;;
    *)
        echo "build-init-libc: unknown ASTIA_ARCH '$arch'" >&2
        exit 1
        ;;
esac
target=${ASTIA_TARGET:-$target}
# The builtins, arch flags and libc toolchain follow ASTIA_ARCH: an
# ASTIA_TARGET override for a different architecture would mix them.
case "$target $arch" in
    "x86_64-"*" x86_64"|"aarch64-"*" aarch64") ;;
    *)
        echo "build-init-libc: ASTIA_TARGET '$target' does not match ASTIA_ARCH '$arch'" >&2
        exit 1
        ;;
esac
clang=${CLANG:-clang}
clang_path=$(command -v "$clang")
python=${PYTHON:-python3}

libc_build=$build/libc
cache=$libc_build/CMakeCache.txt
if [ -f "$cache" ]; then
    cached_source=$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "$cache" | head -n 1)
    if [ -n "$cached_source" ] && [ "$cached_source" != "$root/libc" ]; then
        echo "stale libc CMake cache: $cached_source; removing $libc_build" >&2
        rm -rf -- "$libc_build"
        if [ "$external_sysroot" -eq 0 ] && [ "$sysroot" = "$build/sysroot" ]; then
            echo "removing generated default sysroot: $sysroot" >&2
            rm -rf -- "$sysroot"
        fi
    fi
fi

resource_dir=$($clang --target="$target" -print-resource-dir)
builtins=$(find "$resource_dir" -name "$builtins_name" -print -quit)
if [ -z "$builtins" ] && [ "$arch" = aarch64 ]; then
    # Fallback only: prefer clang's own resource builtins above.  Some clang
    # packages ship no bare-metal aarch64 builtins, and the userspace CI
    # installs g++-aarch64-linux-gnu; libgcc supplies only the compiler
    # runtime helpers (__divti3, ...) and is ABI-compatible with the Astia
    # sysroot's libc.
    builtins=$(aarch64-linux-gnu-gcc -print-libgcc-file-name)
fi
if [ -z "$builtins" ]; then
    echo "clang compiler builtins not found below $resource_dir" >&2
    exit 1
fi

"$python" "$root/tools/astia_version.py" \
    --root "$root" --output "$build/version.json"
version_metadata=$(cat "$build/version.json")
version=$("$python" -c 'import json, sys; print(json.load(open(sys.argv[1]))["version"])' \
    "$build/version.json")

libc_revision=$(
    {
        find "$root/libc" -type f -exec sha256sum {} +
        find "$root/utils/astiautils" -type f -exec sha256sum {} +
        find "$root/kernel/include/astia/api" -type f -exec sha256sum {} +
        sha256sum "$root/toolchain/build-init-libc.sh" \
            "$root/toolchain/$toolchain" "$clang_path" \
            "$root/tools/astia_version.py" "$root/cmake/AstiaVersion.cmake"
        "$clang" --version
        printf '%s\n' "$version_metadata" "$sysroot" "$target" "$external_sysroot"
    } | sort | sha256sum | awk '{print $1}'
)
if [ ! -f "$cache" ] || [ ! -f "$libc_build/.astia-config-key" ] ||
    [ "$(cat "$libc_build/.astia-config-key")" != "$libc_revision" ]; then
    ASTIA_VERSION_OVERRIDE="$version" \
    cmake -S "$root/libc" -B "$libc_build" \
        -DCMAKE_TOOLCHAIN_FILE="$root/toolchain/$toolchain" \
        -DASTIA_BUILD_TESTS=OFF \
        -DASTIA_LIBC_SHARED_BUILTINS="$builtins" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_INCLUDEDIR=lib/include \
        -DCMAKE_INSTALL_PREFIX="$sysroot"
    printf '%s\n' "$libc_revision" >"$libc_build/.astia-config-key"
fi
cmake --build "$libc_build" -j "${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)}"
cmake --install "$libc_build"

# The shared userspace helper library rides along in the same sysroot, so
# components can include <astia/utils/...> and link -lastiautils.  It is
# built for the same arch as the sysroot: astiautils/build.sh selects its
# target from ASTIA_ARCH.
if [ -f "$root/utils/astiautils/build.sh" ]; then
    ASTIA_ARCH="$arch" CLANG="$clang" ASTIA_SYSROOT="$sysroot" \
        ASTIAUTILS_BUILD="$build/astiautils-output" \
        sh "$root/utils/astiautils/build.sh"
    mkdir -p "$sysroot/lib/include/astia/utils"
    install -m 0644 "$root/utils/astiautils/include/astia/utils/"*.h \
        "$sysroot/lib/include/astia/utils/"
    install -m 0755 "$build/astiautils-output/lib/libastiautils.so.1.0.0" \
        "$sysroot/lib/libastiautils.so.1.0.0"
    ln -sfn libastiautils.so.1.0.0 "$sysroot/lib/libastiautils.so.1"
    ln -sfn libastiautils.so.1 "$sysroot/lib/libastiautils.so"
fi

# libc is a standalone component and generates astia/version.h from its own
# release tags.  Userspace built against this sysroot has to see the Astia
# (kernel) version instead: uname reports the version compiled into the kernel,
# and tests such as coreutils compare against the header.  Prefer the header
# CMake generated for this build; fall back to the metadata derived above.
mkdir -p "$sysroot/lib/include/astia"
if [ -n "${ASTIA_VERSION_INCLUDE_DIR:-}" ] &&
    [ -f "$ASTIA_VERSION_INCLUDE_DIR/astia/version.h" ]; then
    install -m 0644 "$ASTIA_VERSION_INCLUDE_DIR/astia/version.h" \
        "$sysroot/lib/include/astia/version.h"
    install -m 0644 "$ASTIA_VERSION_INCLUDE_DIR/astia/version.hpp" \
        "$sysroot/lib/include/astia/version.hpp"
else
    "$python" - "$build/version.json" "$sysroot/lib/include/astia" <<'PY'
import json
import pathlib
import sys

metadata = json.loads(pathlib.Path(sys.argv[1]).read_text())
output = pathlib.Path(sys.argv[2])
output.mkdir(parents=True, exist_ok=True)


def flag(name):
    return 1 if metadata.get(name) else 0


(output / "version.h").write_text(
    "#ifndef ASTIA_VERSION_H\n"
    "#define ASTIA_VERSION_H\n"
    f"#define ASTIA_VERSION_MAJOR {int(metadata['major'])}\n"
    f"#define ASTIA_VERSION_MINOR {int(metadata['minor'])}\n"
    f"#define ASTIA_VERSION_PATCH {int(metadata['patch'])}\n"
    f'#define ASTIA_VERSION_STRING "{metadata["version"]}"\n'
    f'#define ASTIA_VERSION_PACKAGE_STRING "{metadata["package_version"]}"\n'
    f'#define ASTIA_VERSION_SHA "{metadata["sha"]}"\n'
    f"#define ASTIA_VERSION_DIRTY {flag('dirty')}\n"
    f"#define ASTIA_VERSION_RELEASE {flag('release')}\n"
    "#endif\n"
)
(output / "version.hpp").write_text(
    "#pragma once\n\n#include <astia/version.h>\n"
)
PY
fi

libc_so="$sysroot/lib/libc.so"
if [ ! -f "$libc_so" ]; then
    echo "Astia sysroot missing: $libc_so" >&2
    exit 1
fi

mkdir -p "$build/image"
common_flags="--target=$target -ffreestanding -fPIE -fno-stack-protector -fno-asynchronous-unwind-tables $arch_flags"
compile_flags() {
    "$clang" --target="$target" -ffreestanding -fPIE \
        -fno-stack-protector -fno-asynchronous-unwind-tables $arch_flags "$@"
}

image_revision=$(
    {
        sha256sum "$root/toolchain/build-init-libc.sh" \
            "$root/kernel/tests/crt0.S" "$root/kernel/tests/init_libc.c" \
            "$root/toolchain/$toolchain" "$clang_path"
        "$clang" --version
        printf '%s\n' "$common_flags" "$resource_dir/include" \
            "$sysroot/lib/include" "$target" "$sysroot"
    } | sha256sum | awk '{print $1}'
)
crt0_key=$(printf '%s\n' "$image_revision" | sha256sum | awk '{print $1}')
if [ ! -f "$build/image/crt0.o" ] ||
    [ ! -f "$build/image/crt0.key" ] ||
    [ "$(cat "$build/image/crt0.key")" != "$crt0_key" ]; then
    compile_flags -c -o "$build/image/crt0.o" "$root/kernel/tests/crt0.S"
    printf '%s\n' "$crt0_key" >"$build/image/crt0.key"
fi
init_key=$(
    {
        sha256sum "$root/kernel/tests/init_libc.c" \
            "$sysroot/lib/libastia_libc.a" "$libc_so"
        printf '%s\n' "$image_revision"
    } | sha256sum | awk '{print $1}'
)
if [ ! -f "$build/image/init_libc.o" ] ||
    [ ! -f "$build/image/init_libc.key" ] ||
    [ "$(cat "$build/image/init_libc.key")" != "$init_key" ]; then
    compile_flags -fno-builtin -nostdinc \
        -isystem "$resource_dir/include" -isystem "$sysroot/lib/include" -c \
        -o "$build/image/init_libc.o" "$root/kernel/tests/init_libc.c"
    printf '%s\n' "$init_key" >"$build/image/init_libc.key"
fi
link_key=$(
    {
        sha256sum "$build/image/crt0.o" "$build/image/init_libc.o" \
            "$libc_so" "$builtins"
        printf '%s\n' "$image_revision"
    } | sha256sum | awk '{print $1}'
)
if [ ! -f "$build/image/init_libc" ] ||
    [ ! -f "$build/image/init_libc.link-key" ] ||
    [ "$(cat "$build/image/init_libc.link-key")" != "$link_key" ]; then
    compile_flags -nostdlib -Wl,-Bdynamic -Wl,-pie -Wl,-e,_start \
        -Wl,--dynamic-linker=/lib/ld.astia.so -Wl,-rpath-link,"$sysroot/lib" \
        -o "$build/image/init_libc" "$build/image/crt0.o" "$build/image/init_libc.o" \
        "$libc_so" "$builtins"
    printf '%s\n' "$link_key" >"$build/image/init_libc.link-key"
fi
cp -f "$libc_so" "$build/image/libc.so"

file "$build/image/init_libc"

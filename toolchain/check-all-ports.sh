#!/bin/sh
# check-all-ports.sh - configure and build the Astia generic kernel for every
# port the CI build matrix covers, in parallel, from one tree.
#
#   usage: toolchain/check-all-ports.sh [options] [port...]
#
#   options:
#     -j N   concurrent port builds (default 4)
#     -n N   ninja jobs inside one port build (default 2)
#     -s DIR scratch directory (default <repo>/build/check-all-ports)
#     -h     this help
#
#   ports: aarch64 armv7 i686 mips mips64 ppc ppc64 riscv32 riscv64 x86_64
#          (default: all of them; sparc and sun4i are separate ports outside
#          the matrix)
#
# Each port is configured with ASTIA_BUILD_TESTS=OFF, its own toolchain file
# and its ASTIA_<ARCH>_GENERIC option on, then `astiakrn` is built.  The script
# prints a port -> OK/BROKEN table and exits 1 if any port is broken; a broken
# port's configure/build log is <scratch>/<port>.log.
#
# It is the manual version of the CI build matrix (which only builds the
# bring-up image), so a generic-kernel link break shows up here first.  The
# scratch directory must be on disk: builds are large and /tmp is often
# RAM-backed, so TMPDIR is pointed there too.
#
# Requires each port's cross toolchain exactly as the CI matrix does (see
# .github/workflows/ci.yml).

set -u

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
kernel=$root/kernel
scratch=${ASTIA_PORT_SCRATCH:-$root/build/check-all-ports}
build_jobs=${ASTIA_PORT_JOBS:-4}
ninja_jobs=${ASTIA_PORT_NINJA_JOBS:-2}

usage() {
    sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'
}

# port -> "arch toolchain platform boot generic-option" ("-" for none).
port_parameters() {
    case $1 in
    aarch64) printf '%s\n' "aarch64 aarch64-virt virt virt ASTIA_AARCH64_GENERIC" ;;
    armv7) printf '%s\n' "armv7 armv7-virt virt virt ASTIA_ARMV7_GENERIC" ;;
    i686) printf '%s\n' "i686 i686-pc pc pc ASTIA_I686_GENERIC" ;;
    mips) printf '%s\n' "mips mips-malta malta malta ASTIA_MIPS_GENERIC" ;;
    mips64) printf '%s\n' "mips64 mips64-malta malta malta ASTIA_MIPS64_GENERIC" ;;
    ppc) printf '%s\n' "ppc ppc-e500 e500 virt ASTIA_PPC_GENERIC" ;;
    ppc64) printf '%s\n' "ppc64 ppc64-pseries pseries pseries ASTIA_PPC64_GENERIC" ;;
    riscv32) printf '%s\n' "riscv32 riscv32-virt virt virt ASTIA_RISCV32_GENERIC" ;;
    riscv64) printf '%s\n' "riscv64 riscv64-virt virt virt ASTIA_RISCV64_GENERIC" ;;
    x86_64) printf '%s\n' "x86_64 - pc virt -" ;;
    *) return 1 ;;
    esac
}

build_one() {
    port=$1
    result=$scratch/results/$port
    log=$scratch/$port.log
    dir=$scratch/build-$port

    if ! parameters=$(port_parameters "$port"); then
        printf 'unknown port %s\n' "$port" >"$log"
        printf 'BROKEN\n' >"$result"
        return
    fi

    set -- $parameters
    arch=$1 toolchain=$2 platform=$3 boot=$4 generic=$5

    toolchain_option=
    if [ "$toolchain" != - ]; then
        toolchain_option="-DCMAKE_TOOLCHAIN_FILE=$kernel/cmake/toolchain-$toolchain.cmake"
    fi
    generic_option=
    if [ "$generic" != - ]; then
        generic_option="-D$generic=ON"
    fi

    {
        cmake -S "$kernel" -B "$dir" -G Ninja \
            ${toolchain_option:+"$toolchain_option"} \
            -DARCH="$arch" -DPLATFORM="$platform" -DBOOT="$boot" \
            -DASTIA_BUILD_TESTS=OFF -DCMAKE_BUILD_TYPE=Debug \
            ${generic_option:+"$generic_option"} &&
            cmake --build "$dir" --target astiakrn -j "$ninja_jobs"
    } >"$log" 2>&1

    if [ $? -eq 0 ]; then
        printf 'OK\n' >"$result"
    else
        printf 'BROKEN\n' >"$result"
    fi
}

# Internal re-entry: one port per process so xargs bounds the parallelism.
if [ "${1:-}" = --build-one ]; then
    mkdir -p "$scratch/results" "$scratch/tmp"
    export TMPDIR=$scratch/tmp
    build_one "$2"
    exit 0
fi

while getopts "j:n:s:h" option; do
    case $option in
    j) build_jobs=$OPTARG ;;
    n) ninja_jobs=$OPTARG ;;
    s) scratch=$OPTARG ;;
    h)
        usage
        exit 0
        ;;
    *)
        usage >&2
        exit 2
        ;;
    esac
done

shift $((OPTIND - 1))

for value in "$build_jobs" "$ninja_jobs"; do
    case $value in
    '' | *[!0-9]* | 0)
        printf 'check-all-ports: -j/-n need a positive integer, got %s\n' \
            "$value" >&2
        exit 2
        ;;
    esac
done

ports=${*:-"aarch64 armv7 i686 mips mips64 ppc ppc64 riscv32 riscv64 x86_64"}

mkdir -p "$scratch/results" "$scratch/tmp"
export TMPDIR=$scratch/tmp
export ASTIA_PORT_SCRATCH=$scratch
export ASTIA_PORT_NINJA_JOBS=$ninja_jobs
rm -f "$scratch"/results/*

printf '%s\n' $ports | xargs -n 1 -P "$build_jobs" "$0" --build-one

printf '%-8s %s\n' port result
printf '%-8s %s\n' ------ ------
broken=0
for port in $ports; do
    result=$(cat "$scratch/results/$port" 2>/dev/null || printf 'BROKEN')
    printf '%-8s %s\n' "$port" "$result"
    if [ "$result" != OK ]; then
        broken=$((broken + 1))
        printf '         log: %s\n' "$scratch/$port.log"
    fi
done

if [ "$broken" -ne 0 ]; then
    printf '%d port(s) broken\n' "$broken"
    exit 1
fi

printf 'all %d port(s) OK\n' \
    "$(printf '%s\n' $ports | wc -l | tr -d ' ')"

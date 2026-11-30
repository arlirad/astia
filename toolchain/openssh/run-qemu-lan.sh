#!/bin/sh
set -eu

# End-to-end SSH test between two Astia guests.
#
# The server guest runs sshd behind a host-forwarded TCP port.  The client
# guest connects to 10.0.2.2 (its QEMU user-net gateway, which the host
# forwards to the server guest) with the throwaway test key and runs one
# command.  Both guests use the same kernel/module/initrd build.

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
build=${OPENSSH_BUILD:-$root/build/openssh}
source=${OPENSSH_SOURCE:-$root/user/openssh}
sysroot=${ASTIA_SYSROOT:-$build/sysroot}
crt0=${ASTIA_CRT0:-$build/astia/image/crt0.o}
test_build=${ASTIA_TEST_BUILD:-$root/build-tests}
kernel=${ASTIA_KERNEL:-$test_build/kernel/src/astiakrn_runtime}
base=${ASTIA_INITRD:-$test_build/kernel/tests/fixtures/boot_initrd.cpio}
shell_binary=${OPENSSH_SHELL_BINARY:-$root/build/user/zsh/output/zsh}
work=${OPENSSH_LAN_RUN:-/tmp/astia-openssh-lan}
qemu=${QEMU:-qemu-system-x86_64}
clang=${CLANG:-clang}
target=${ASTIA_TARGET:-x86_64-unknown-elf}
timeout_seconds=${OPENSSH_LAN_BOOT_TIMEOUT:-180}
guest_net=${OPENSSH_GUEST_NET:-}
guest_addr=${OPENSSH_GUEST_ADDR:-}
key_dir=${OPENSSH_TEST_KEY_DIR:-$build/test}

for command in "$qemu" ssh ssh-keygen timeout python3 sh; do
    command -v "$command" >/dev/null 2>&1 || {
        echo "openssh: required host command not found: $command" >&2
        exit 1
    }
done

set +e
OPENSSH_BUILD="$build" OPENSSH_SOURCE="$source" ASTIA_SYSROOT="$sysroot" \
    ASTIA_CRT0="$crt0" CLANG="$clang" "$root/toolchain/build-openssh.sh"
status=$?
set -e
if [ "$status" -eq 3 ]; then
    echo "openssh: prerequisites missing; skipping LAN QEMU test" >&2
    exit 77
fi
[ "$status" -eq 0 ] || exit "$status"

for input in "$kernel" "$base" "$shell_binary"; do
    test -f "$input" || {
        echo "openssh: QEMU test input missing: $input" >&2
        exit 1
    }
done

if [ -z "${OPENSSH_MODULES:-}" ]; then
    OPENSSH_MODULES=
    for module in rtl8139 eth ip udp tcp; do
        path=$test_build/modules/$module/$module.km
        test -f "$path" || {
            echo "openssh: kernel module missing: $path" >&2
            exit 1
        }
        OPENSSH_MODULES="$OPENSSH_MODULES $path"
    done
fi

rm -rf "$work"
mkdir -p "$work"
resource_dir=$("$clang" --target="$target" -print-resource-dir)
builtins=$(find "$resource_dir" -name "libclang_rt.builtins-x86_64.a" -print -quit)
if [ -z "$builtins" ]; then
    echo "openssh: clang compiler builtins not found" >&2
    exit 1
fi
common_flags="--target=$target -U__linux__ -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone -nostdinc -isystem $resource_dir/include -isystem $sysroot/include"

build_init() {
    init_source=$1
    init_object=$2
    init_binary=$3
    # shellcheck disable=SC2086
    "$clang" $common_flags -c "$init_source" -o "$init_object"
    # shellcheck disable=SC2086
    "$clang" $common_flags -nostdlib -nostartfiles -nodefaultlibs -static \
        -Wl,-no-pie -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
        -o "$init_binary" "$crt0" "$init_object" "$sysroot/lib/libastia_libc.a" \
        "$builtins"
}

build_init "$root/toolchain/openssh/openssh-sshd-init.c" "$work/sshd-init.o" \
    "$work/sshd-init"
build_init "$root/toolchain/openssh/openssh-ssh-init.c" "$work/ssh-init.o" \
    "$work/ssh-init"

port=$(python3 - <<'PY'
import socket

sock = socket.socket()
sock.bind(("127.0.0.1", 0))
print(sock.getsockname()[1])
sock.close()
PY
)

host=$(python3 - "$guest_net" <<'PY'
import ipaddress
import sys

net = sys.argv[1]
if not net:
    print("10.0.2.2")
else:
    print(ipaddress.ip_network(net, strict=False).network_address + 2)
PY
)

netarg=
if [ -n "$guest_net" ]; then
    if [ -z "$guest_addr" ]; then
        echo "openssh: OPENSSH_GUEST_NET also needs OPENSSH_GUEST_ADDR" >&2
        exit 2
    fi
    netarg=",net=$guest_net,dhcpstart=$guest_addr"
fi

OPENSSH_TEST_INIT="$work/sshd-init" \
    OPENSSH_SHELL_BINARY="$shell_binary" \
    OPENSSH_TEST_KEY_DIR="$key_dir" \
    OPENSSH_LIBC_SO="$sysroot/lib/libc.so" \
    OPENSSH_MODULES="$OPENSSH_MODULES" \
    "$root/toolchain/package-openssh-initrd.sh" "$base" "$build" \
    "$work/server-initrd.cpio"
server_initrd=$("$root/toolchain/compress-initrd.sh" "$work/server-initrd.cpio")

OPENSSH_TEST_INIT="$work/ssh-init" \
    OPENSSH_SHELL_BINARY="$shell_binary" \
    OPENSSH_TEST_KEY_DIR="$key_dir" \
    OPENSSH_LIBC_SO="$sysroot/lib/libc.so" \
    OPENSSH_MODULES="$OPENSSH_MODULES" \
    OPENSSH_TEST_TARGET="$host $port" \
    "$root/toolchain/package-openssh-initrd.sh" "$base" "$build" \
    "$work/client-initrd.cpio"
client_initrd=$("$root/toolchain/compress-initrd.sh" "$work/client-initrd.cpio")

server_log=$work/server.log
client_log=$work/client.log

"$qemu" -m 256M -kernel "$kernel" -initrd "$server_initrd" \
    -device rtl8139,netdev=net0 \
    -netdev "user,id=net0$netarg,hostfwd=tcp:127.0.0.1:$port-:22" \
    -serial "file:$server_log" -display none -monitor none -no-reboot >/dev/null 2>&1 &
server_pid=$!
client_pid=
trap 'kill "$server_pid" ${client_pid:+"$client_pid"} 2>/dev/null || true; wait 2>/dev/null || true' EXIT INT TERM

wait_for() {
    log=$1
    pattern=$2
    deadline=$3
    while [ "$(date +%s)" -lt "$deadline" ]; do
        if grep -qF "$pattern" "$log" 2>/dev/null; then
            return 0
        fi
        sleep 1
    done
    return 1
}

deadline=$(( $(date +%s) + timeout_seconds ))
if ! wait_for "$server_log" "openssh-sshd-init: ready" "$deadline"; then
    cat "$server_log" >&2 || true
    echo "openssh: server guest never became ready" >&2
    exit 1
fi

deadline=$(( $(date +%s) + timeout_seconds ))
if ! wait_for "$server_log" "Server listening on" "$deadline"; then
    cat "$server_log" >&2 || true
    echo "openssh: server guest never started listening" >&2
    exit 1
fi

preflight_ok=0
attempt=0
while [ "$attempt" -lt 15 ]; do
    if ssh -p "$port" -i "$key_dir/client_key" -o IdentitiesOnly=yes \
        -o BatchMode=yes -o StrictHostKeyChecking=no \
        -o UserKnownHostsFile=/dev/null -o ConnectTimeout=3 \
        -o PreferredAuthentications=publickey user@127.0.0.1 true; then
        preflight_ok=1
        break
    fi
    attempt=$((attempt + 1))
    sleep 1
done
if [ "$preflight_ok" -ne 1 ]; then
    cat "$server_log" >&2 || true
    echo "openssh: host preflight against the server guest failed" >&2
    exit 1
fi

"$qemu" -m 256M -kernel "$kernel" -initrd "$client_initrd" \
    -device rtl8139,netdev=net0 \
    -netdev "user,id=net0$netarg" \
    -serial "file:$client_log" -display none -monitor none -no-reboot >/dev/null 2>&1 &
client_pid=$!

deadline=$(( $(date +%s) + timeout_seconds ))
if ! wait_for "$client_log" "openssh-ssh-init: ok" "$deadline"; then
    cat "$client_log" >&2 || true
    echo "openssh: client guest did not complete the SSH command" >&2
    exit 1
fi

if ! grep -qF "astia-lan-ssh-ok" "$client_log"; then
    cat "$client_log" >&2 || true
    echo "openssh: client did not receive the remote command output" >&2
    exit 1
fi

echo "openssh: LAN QEMU test passed (client -> $host:$port)"

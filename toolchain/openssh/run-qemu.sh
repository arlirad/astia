#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
mode=${OPENSSH_QEMU_MODE:-sshd}
build=${OPENSSH_BUILD:-$root/build/openssh}
sysroot=${ASTIA_SYSROOT:-$build/sysroot}
crt0=${ASTIA_CRT0:-$build/sysroot/lib/crt0.o}
kernel=${ASTIA_KERNEL:-$root/kernel/build-tests/src/astiakrn_runtime}
base=${ASTIA_INITRD:-$root/kernel/build-tests/tests/fixtures/boot_initrd.cpio}
work=${OPENSSH_QEMU_RUN:-/tmp/astia-openssh-qemu}
qemu=${QEMU:-qemu-system-x86_64}
clang=${CLANG:-clang}
target=${ASTIA_TARGET:-x86_64-unknown-elf}
timeout_seconds=${OPENSSH_QEMU_BOOT_TIMEOUT:-90}
key_dir=${OPENSSH_TEST_KEY_DIR:-$build/test}
client_key=$key_dir/client_key
shell_binary=${OPENSSH_SHELL_BINARY:-$build/bin/zsh}
initrd=$work/openssh-initrd.cpio
log=$work/qemu.log

case "$mode" in
    sshd|loopback) ;;
    *)
        echo "openssh: OPENSSH_QEMU_MODE must be sshd or loopback" >&2
        exit 2
        ;;
esac

for command in "$qemu" ssh ssh-keygen timeout python3; do
    command -v "$command" >/dev/null 2>&1 || {
        echo "openssh: required host command not found: $command" >&2
        exit 1
    }
done
OPENSSH_BUILD="$build" "$root/toolchain/install-openssh-package.sh"

for input in "$kernel" "$base"; do
    test -f "$input" || {
        echo "openssh: QEMU test input missing: $input" >&2
        exit 1
    }
done

if [ ! -f "$shell_binary" ]; then
    echo "openssh: guest shell unavailable: $shell_binary" >&2
    echo "openssh: the zsh package should have provided it; set" >&2
    echo "openssh: OPENSSH_SHELL_BINARY to override; skipping $mode QEMU test" >&2
    exit 77
fi

# AF_INET sockets come from the ip/eth/rtl8139 modules, so the test initrd has
# to carry them; the kernel loads every mod/*.km at boot.
if [ -z "${OPENSSH_MODULES:-}" ] && [ -n "${ASTIA_TEST_BUILD:-}" ]; then
    OPENSSH_MODULES=
    for module in rtl8139 eth ip udp tcp; do
        path=$ASTIA_TEST_BUILD/modules/$module/$module.km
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
common_flags="--target=$target -U__linux__ -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone -nostdinc -isystem $resource_dir/include -isystem $sysroot/lib/include"
# shellcheck disable=SC2086
"$clang" $common_flags -c "$root/toolchain/openssh/openssh-sshd-init.c" \
    -o "$work/openssh-sshd-init.o"
# shellcheck disable=SC2086
"$clang" $common_flags -nostdlib -nostartfiles -nodefaultlibs -static \
    -Wl,-no-pie -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/openssh-sshd-init" "$crt0" "$work/openssh-sshd-init.o" \
    "$sysroot/lib/libastia_libc.a" "$builtins"

OPENSSH_TEST_INIT="$work/openssh-sshd-init" \
    OPENSSH_SHELL_BINARY="$shell_binary" \
    OPENSSH_TEST_KEY_DIR="$key_dir" \
    OPENSSH_LIBC_SO="$build/lib/libc.so" \
    OPENSSH_LD_SO="$build/lib/ld.astia.so" \
    OPENSSH_MODULES="${OPENSSH_MODULES:-}" \
    "$root/toolchain/package-openssh-initrd.sh" "$base" "$build" "$initrd"

initrd=$("$root/toolchain/compress-initrd.sh" "$initrd")

port=${OPENSSH_QEMU_PORT:-}
if [ -z "$port" ]; then
    port=$(python3 - <<'PY'
import socket

sock = socket.socket()
sock.bind(("127.0.0.1", 0))
print(sock.getsockname()[1])
sock.close()
PY
)
fi

"$qemu" -m 256M -kernel "$kernel" -initrd "$initrd" \
    -device rtl8139,netdev=net0 \
    -netdev "user,id=net0,hostfwd=tcp:127.0.0.1:$port-:22" \
    -serial "file:$log" -display none -monitor none -no-reboot >/dev/null 2>&1 &
qemu_pid=$!
trap 'kill "$qemu_pid" 2>/dev/null || true; wait "$qemu_pid" 2>/dev/null || true' EXIT INT TERM

deadline=$(( $(date +%s) + timeout_seconds ))
while [ "$(date +%s)" -lt "$deadline" ]; do
    if ! kill -0 "$qemu_pid" 2>/dev/null; then
        cat "$log" >&2 || true
        echo "openssh: QEMU exited before sshd became ready" >&2
        exit 1
    fi
    # Wait for the listener itself: connecting before sshd binds makes QEMU
    # reset the connection, and sshd penalises the repeated pre-auth attempts.
    if grep -q 'Server listening on 0[.]0[.]0[.]0 port 22' "$log" 2>/dev/null &&
        ssh -p "$port" -i "$client_key" -o IdentitiesOnly=yes -o BatchMode=yes \
            -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null \
            -o ConnectTimeout=5 -o PreferredAuthentications=publickey \
            user@127.0.0.1 true >/dev/null 2>&1; then
        break
    fi
    sleep 1
done
if [ "$(date +%s)" -ge "$deadline" ]; then
    cat "$log" >&2 || true
    echo "openssh: timed out waiting for sshd on 127.0.0.1:$port" >&2
    exit 1
fi

# The guest console doubles as the session terminal, so kernel messages can
# land in the command output; strip them before comparing.
filter_guest_log() {
    printf '%s\n' "$1" |
        grep -v -E '^\[ *[0-9]+\.[0-9]+ +(INFO|WARN|ERROR|PANIC)\]'
}

ssh_host() {
    ssh -p "$port" -i "$client_key" -o IdentitiesOnly=yes -o BatchMode=yes \
        -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null \
        -o LogLevel=ERROR -o ConnectTimeout=20 \
        -o PreferredAuthentications=publickey "$@"
}

# A just-accepted session can still drop while sshd finishes its rexec, so give
# the first command a bounded number of attempts before failing the test.
# The guest runs under TCG on a shared runner: five seconds was tight enough
# that a busy host made sshd miss the banner window, so allow a full retry
# budget without slowing the passing path.
attempt=0
command_error=$work/ssh-attempt.err
while :; do
    attempt=$((attempt + 1))
    if output=$(ssh_host user@127.0.0.1 "echo astia-ssh-ok" 2>"$command_error"); then
        break
    fi
    printf 'openssh: attempt %d failed: stdout [%s] stderr [%s]\n' \
        "$attempt" "$output" "$(cat "$command_error")" >&2
    if [ "$attempt" -ge 6 ]; then
        cat "$log" >&2 || true
        echo "openssh: host ssh command failed" >&2
        exit 1
    fi
    sleep 2
done
[ "$(filter_guest_log "$output")" = "astia-ssh-ok" ] || {
    echo "openssh: unexpected host ssh output: $output" >&2
    exit 1
}

wrong_key=$key_dir/wrong_key
if [ ! -f "$wrong_key" ]; then
    ssh-keygen -q -t ed25519 -N '' -f "$wrong_key"
fi
if ssh -p "$port" -i "$wrong_key" -o IdentitiesOnly=yes -o BatchMode=yes \
    -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null \
    -o ConnectTimeout=5 -o PreferredAuthentications=publickey \
    user@127.0.0.1 true >/dev/null 2>&1; then
    echo "openssh: sshd accepted an unauthorized key" >&2
    exit 1
fi

if ssh -p "$port" -o BatchMode=yes -o StrictHostKeyChecking=no \
    -o UserKnownHostsFile=/dev/null -o ConnectTimeout=5 \
    -o PubkeyAuthentication=no -o PreferredAuthentications=password \
    -o NumberOfPasswordPrompts=0 user@127.0.0.1 true >/dev/null 2>&1; then
    echo "openssh: sshd accepted password authentication" >&2
    exit 1
fi

if ssh_host -l root 127.0.0.1 true >/dev/null 2>&1; then
    echo "openssh: sshd accepted root login" >&2
    exit 1
fi

if [ "$mode" = loopback ]; then
    output=$(ssh_host user@127.0.0.1 \
        '/usr/bin/ssh -p 22 -i /etc/ssh/test_client_key -o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o PreferredAuthentications=publickey user@127.0.0.1 echo astia-ssh-loopback-ok') || {
        cat "$log" >&2 || true
        echo "openssh: guest ssh loopback command failed" >&2
        exit 1
    }
    [ "$(filter_guest_log "$output")" = "astia-ssh-loopback-ok" ] || {
        echo "openssh: unexpected guest ssh output: $output" >&2
        exit 1
    }
fi

echo "openssh: $mode QEMU test passed"

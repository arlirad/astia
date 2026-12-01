#!/bin/sh
set -eu

# End-to-end HTTPS test: boot Astia under QEMU user networking, fetch a page
# from a host-side TLS server with the built curl, and prove that a request
# trusting the wrong CA is rejected.  The guest reaches the host through the
# user-net gateway 10.0.2.2, which is also the name in the server certificate.
#
# Exit 77 means the prerequisites (kernel, initrd, curl) were not built; the
# caller can treat that as a skip.

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
build=${CURL_BUILD:-$root/build/user/curl}
curl_binary=${ASTIA_CURL_BINARY:-}
sysroot=${ASTIA_SYSROOT:-$build/sysroot}
crt0=${ASTIA_CRT0:-$build/astia/image/crt0.o}
kernel=${ASTIA_KERNEL:-$root/build/kernel/src/astiakrn_runtime}
base=${ASTIA_INITRD:-$root/build/kernel/tests/fixtures/boot_initrd.cpio}
modules_dir=${ASTIA_MODULES_DIR:-$root/build/modules}
work=${TLS_TEST_RUN:-/tmp/astia-tls-curl-qemu}
qemu=${QEMU:-qemu-system-x86_64}
clang=${CLANG:-clang}
target=${ASTIA_TARGET:-x86_64-unknown-elf}
cpio=${ASTIA_CPIO:-cpio}
timeout_seconds=${TLS_TEST_TIMEOUT:-120}
initrd=$work/initrd.cpio
log=$work/qemu.log

for command in "$qemu" "$cpio" python3 install; do
    command -v "$command" >/dev/null 2>&1 || {
        echo "tls: required host command not found: $command" >&2
        exit 1
    }
done

if [ -z "$curl_binary" ]; then
    if [ ! -d "$root/user/curl" ]; then
        echo "tls: curl source is missing; initialize the userspace submodules" >&2
        exit 77
    fi
    CURL_BUILD="$build" ASTIA_SYSROOT="$sysroot" ASTIA_CRT0="$crt0" \
        CLANG="$clang" "$root/toolchain/build-curl.sh"
    curl_binary=$build/output/curl
fi

modules=
for module in rtl8139 eth ip udp tcp; do
    path=$modules_dir/$module/$module.km
    test -f "$path" || {
        echo "tls: kernel module missing: $path" >&2
        exit 77
    }
    modules="$modules $path"
done

for input in "$curl_binary" "$kernel" "$base" "$sysroot/lib/libc.so" "$crt0"; do
    test -f "$input" || {
        echo "tls: QEMU test input missing: $input" >&2
        exit 77
    }
done

rm -rf "$work"
mkdir -p "$work/root/bin" "$work/root/sbin" "$work/root/etc/tls" \
    "$work/root/etc/ssl/certs" "$work/root/lib" "$work/root/tmp" "$work/root/mod" \
    "$work/www" "$work/certs"
(cd "$work/root" && "$cpio" -id --quiet --no-absolute-filenames) <"$base"

if [ ! -f "$work/root/lib/ld.astia.so" ]; then
    echo "tls: base initrd is missing /lib/ld.astia.so" >&2
    exit 1
fi

install -m 0755 "$curl_binary" "$work/root/bin/curl"
install -m 0755 "$sysroot/lib/libc.so" "$work/root/lib/libc.so"
# curl links mbedTLS dynamically; the guest loader resolves NEEDED names from
# /lib, so the shared libraries have to travel with the binary.
for library in libmbedtls.so libmbedx509.so libmbedcrypto.so; do
    if [ ! -f "$sysroot/lib/$library" ]; then
        echo "tls: sysroot is missing $library; run toolchain/build-mbedtls.sh" >&2
        exit 1
    fi
    install -m 0755 "$sysroot/lib/$library" "$work/root/lib/$library"
done
for module in $modules; do
    install -m 0644 "$module" "$work/root/mod/"
done

printf 'astia-tls-ok\n' >"$work/www/index.html"

resource_dir=$("$clang" --target="$target" -print-resource-dir)
builtins=$(find "$resource_dir" -name "libclang_rt.builtins-x86_64.a" -print -quit)
if [ -z "$builtins" ]; then
    echo "tls: clang compiler builtins not found" >&2
    exit 1
fi
common_flags="--target=$target -U__linux__ -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone -nostdinc -isystem $resource_dir/include -isystem $sysroot/include"
# shellcheck disable=SC2086
"$clang" $common_flags -c "$root/toolchain/tls/curl-https-init.c" \
    -o "$work/curl-https-init.o"
# shellcheck disable=SC2086
"$clang" $common_flags -nostdlib -nostartfiles -nodefaultlibs -static \
    -Wl,-no-pie -Wl,-e,_start -Wl,-Ttext-segment=0x40000000 \
    -o "$work/root/sbin/init" "$crt0" "$work/curl-https-init.o" \
    "$sysroot/lib/libastia_libc.a" "$builtins"

port=$(python3 - <<'PY'
import socket

sock = socket.socket()
sock.bind(("127.0.0.1", 0))
print(sock.getsockname()[1])
sock.close()
PY
)

OPENSSL=${OPENSSL:-openssl} "$root/toolchain/tls/make-test-certs.sh" \
    "$work/certs" >/dev/null

python3 "$root/toolchain/tls/https-server.py" --root "$work/www" \
    --cert "$work/certs/server.pem" --key "$work/certs/server-key.pem" \
    --host 0.0.0.0 --port "$port" >"$work/server.log" 2>&1 &
server_pid=$!
qemu_pid=
cleanup() {
    kill "$server_pid" 2>/dev/null || true
    wait "$server_pid" 2>/dev/null || true

    if [ -n "$qemu_pid" ]; then
        kill "$qemu_pid" 2>/dev/null || true
        wait "$qemu_pid" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

deadline=$(( $(date +%s) + 30 ))
while ! grep -q 'https-server: ready' "$work/server.log" 2>/dev/null; do
    if ! kill -0 "$server_pid" 2>/dev/null; then
        cat "$work/server.log" >&2 || true
        echo "tls: HTTPS server exited before becoming ready" >&2
        exit 1
    fi
    if [ "$(date +%s)" -ge "$deadline" ]; then
        cat "$work/server.log" >&2 || true
        echo "tls: timed out waiting for the HTTPS server" >&2
        exit 1
    fi
    sleep 1
done

printf 'https://10.0.2.2:%s/\n' "$port" >"$work/root/etc/tls/url"
# The positive request uses curl's compiled-in default CA file.
install -m 0644 "$work/certs/test-ca.pem" \
    "$work/root/etc/ssl/certs/ca-certificates.crt"
install -m 0644 "$work/certs/wrong-ca.pem" "$work/root/etc/tls/wrong-ca.pem"

(cd "$work/root" && find mod sbin bin etc lib tmp -print |
    "$cpio" -o --format=newc --quiet) >"$initrd"

initrd=$("$root/toolchain/compress-initrd.sh" "$initrd")

"$qemu" -m 256M -kernel "$kernel" -initrd "$initrd" \
    -device rtl8139,netdev=net0 -netdev user,id=net0 \
    -object "filter-dump,id=dump,netdev=net0,file=$work/net.pcap" \
    -serial "file:$log" -display none -monitor none -no-reboot >/dev/null 2>&1 &
qemu_pid=$!

deadline=$(( $(date +%s) + timeout_seconds ))
while [ "$(date +%s)" -lt "$deadline" ]; do
    if grep -q 'tls-curl-init: ok' "$log" 2>/dev/null; then
        break
    fi
    if ! kill -0 "$qemu_pid" 2>/dev/null; then
        cat "$log" >&2 || true
        echo "tls: QEMU exited before the HTTPS check completed" >&2
        exit 1
    fi
    sleep 1
done

if ! grep -q 'tls-curl-init: ok' "$log" 2>/dev/null; then
    cat "$log" >&2 || true
    echo "tls: timed out waiting for the guest HTTPS check" >&2
    exit 1
fi

grep -q 'tls-curl-init: untrusted CA rejected' "$log" || {
    cat "$log" >&2 || true
    echo "tls: the guest accepted the wrong CA" >&2
    exit 1
}

echo "tls: HTTPS QEMU test passed"

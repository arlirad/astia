#!/bin/sh
# Compress an initrd and print the path to boot with it.
#
# The kernel detects gzip and zstd containers from their magic and
# decompresses them, so tests can hand QEMU the small archive.  A machine
# without zstd keeps the raw cpio, which the kernel also accepts.
set -e

input=${1:-}
if [ -z "$input" ] || [ ! -f "$input" ]; then
    echo "usage: compress-initrd.sh <initrd.cpio>" >&2
    exit 2
fi

if command -v zstd >/dev/null 2>&1; then
    output=$input.zst

    zstd -q --check -c "$input" >"$output"
    printf '%s\n' "$output"
    exit 0
fi

printf '%s\n' "$input"

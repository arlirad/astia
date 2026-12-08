#!/usr/bin/env python3
"""Boot the package-installed dev initrd and run a few real programs in it.

Usage: smoke-package-image.py KERNEL INITRD

The image is the one `cmake --build build --target dev_initrd` produces: the
tree's kernel, init and daemond with the userspace toolset installed from the
package repository.  This script drives the serial console, runs zsh, nano,
curl, wget and pkg, and fails when any command exits non-zero or an expected
marker is missing.

Every command is followed by `echo "RC<n>=$?"`.  The terminal echoes the
command text (`RC<n>=$?`), never the value, so `RC<n>=0` can only come from a
successful command.
"""

from __future__ import annotations

import os
import re
import select
import subprocess
import sys
import time

TIMEOUT_SECONDS = int(os.environ.get("SMOKE_TIMEOUT", "600"))
MEMORY = os.environ.get("SMOKE_MEMORY", "256M")
PROMPT = b"ASTIA_READY>"
REPOSITORY = "https://raw.githubusercontent.com/arlirad/astia-packages/refs/heads/main/"

COMMANDS = [
    ('zsh -c "echo zsh-ok"', b"zsh-ok"),
    ('sh -c "echo sh-ok"', b"sh-ok"),
    ("make --version", b"GNU Make"),
    ("nano --version", b"GNU nano"),
    ("curl --version", b"curl 8"),
    ("wget --version", b"GNU Wget"),
    ("pkg list", b"zsh"),
    # The URL wraps on the 80-column console, so the status is the check.
    (f"pkg -s --repo {REPOSITORY}", None),
    (f"curl -fsS -o /tmp/index.json {REPOSITORY}x86_64/index.json", None),
    ("test -s /tmp/index.json", None),
    ("ls /lib/include/sys/resource.h", b"resource.h"),
    ("echo SMOKE_END", b"SMOKE_END"),
]

# Optional C++ leg: install the compiler from the repository, then build and
# run a program that uses iostream, a container and exception unwinding.  The
# package is large, so the caller should give the guest more memory.
CPP_COMMANDS = [
    (f"pkg -i --repo {REPOSITORY} gcc", None),
    (
        "printf '%s\\n' '#include <iostream>' '#include <vector>' "
        "'int main(){std::vector<int> v{1,2,3};"
        'std::cout<<"cpp ok "<<v.size()<<std::endl;'
        'try{throw 7;}catch(int x){std::cout<<"caught "<<x<<std::endl;}'
        "return 0;}' > /tmp/cpp.cc",
        None,
    ),
    ("g++ -std=c++17 /tmp/cpp.cc -o /tmp/cpp", None),
    ("/tmp/cpp", b"caught 7"),
]


def qemu_command(qemu: str, kernel: str, initrd: str) -> list[str]:
    accel = os.environ.get("SMOKE_ACCEL")
    if not accel:
        accel = "kvm" if os.access("/dev/kvm", os.R_OK | os.W_OK) else "tcg"
    return [
        qemu,
        "-kernel", kernel,
        "-initrd", initrd,
        "-m", MEMORY,
        "-accel", accel,
        "-machine", "q35",
        "-serial", "stdio",
        "-display", "none",
        "-monitor", "none",
        "-no-reboot",
        "-netdev", "user,id=net0",
        "-device", "rtl8139,netdev=net0,mac=52:54:00:12:34:56",
    ]


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: smoke-package-image.py KERNEL INITRD", file=sys.stderr)
        return 2

    kernel, initrd = sys.argv[1], sys.argv[2]
    commands = list(COMMANDS)
    if os.environ.get("SMOKE_CPP"):
        commands += CPP_COMMANDS
    qemu = os.environ.get("QEMU", "qemu-system-x86_64")

    for path in (kernel, initrd):
        if not os.path.exists(path):
            print(f"smoke: {path} does not exist", file=sys.stderr)
            return 2

    process = subprocess.Popen(
        qemu_command(qemu, kernel, initrd),
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )

    lines = [f'{command}; echo "RC{index}=$?"' for index, (command, _) in enumerate(commands)]

    output = bytearray()
    seen_prompts = 0
    next_command = 0
    deadline = time.monotonic() + TIMEOUT_SECONDS

    try:
        while True:
            if time.monotonic() > deadline:
                print(f"smoke: timed out after {TIMEOUT_SECONDS}s", file=sys.stderr)
                break

            ready, _, _ = select.select([process.stdout], [], [], 1.0)
            if not ready:
                if process.poll() is not None:
                    break
                continue

            chunk = os.read(process.stdout.fileno(), 65536)
            if not chunk:
                break
            output.extend(chunk)
            seen_prompts = output.count(PROMPT)

            while next_command < len(commands) and seen_prompts > next_command:
                if os.environ.get("SMOKE_DEBUG"):
                    print(f"smoke: sending {next_command}", file=sys.stderr, flush=True)
                process.stdin.write((lines[next_command] + "\n").encode())
                process.stdin.flush()
                next_command += 1

            last = len(commands) - 1
            if next_command == len(commands) and re.search(rb"RC%d=\d" % last, output):
                break
    finally:
        try:
            process.stdin.write(b"exit\n")
            process.stdin.flush()
        except (BrokenPipeError, ValueError):
            pass
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()

    print(output.decode(errors="replace"))

    failed = False
    for index, (command, marker) in enumerate(commands):
        status = re.search(rb"RC%d=(\d+)" % index, output)
        if status is None:
            print(f"smoke: `{command}` did not report a status", file=sys.stderr)
            failed = True
        elif status.group(1) != b"0":
            print(f"smoke: `{command}` exited {status.group(1).decode()}", file=sys.stderr)
            failed = True
        elif marker is not None and marker not in output:
            print(f"smoke: `{command}` did not print {marker!r}", file=sys.stderr)
            failed = True

    if failed:
        return 1

    print("smoke: package image booted and ran the toolset")
    return 0


if __name__ == "__main__":
    sys.exit(main())

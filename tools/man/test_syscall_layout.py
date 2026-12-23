#!/usr/bin/env python3
"""Regression tests for subsystem syscall discovery and generated links."""

from __future__ import annotations

import json
import re
import subprocess
import sys
import tempfile
from collections.abc import Iterable
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import syscall_enum


def kernel_syscalls(repository: Path) -> dict[str, int]:
    header_path = repository / "kernel" / "src" / "sys" / "syscall.hpp"
    source = str(header_path)
    bodies = [
        body
        for name, body in syscall_enum.enum_bodies(header_path.read_text(), source=source)
        if name == "syscall_id"
    ]
    assert len(bodies) == 1, f"{source}: expected one syscall_id enumeration"
    return dict(
        syscall_enum.resolve_values(
            syscall_enum.parse_enumerators(bodies[0], source=source)
        )
    )


def check_enum_parser() -> None:
    source = "fixture"
    bodies = [
        body
        for name, body in syscall_enum.enum_bodies(
            "enum class syscall_id : u32 {\n"
            "    first = 0,\n"
            "    second,\n"
            "    third = 2\n"
            "};\n",
            source=source,
        )
        if name == "syscall_id"
    ]
    assert len(bodies) == 1
    assert dict(
        syscall_enum.resolve_values(
            syscall_enum.parse_enumerators(bodies[0], source=source)
        )
    ) == {"first": 0, "second": 1, "third": 2}

    decorated = (
        "enum {\n"
        "    /* SYS_GHOST = 7 */\n"
        "    SYS_FIRST = 0,\n"
        "    [[deprecated]] SYS_LAST // no trailing comma\n"
        "        = 1\n"
        "};\n"
    )
    assert syscall_enum.parse_syscall_table(decorated, source=source) == [
        (0, "FIRST"),
        (1, "LAST"),
    ]

    for unparseable in (
        "enum { SYS_FIRST = 0, ??? };",
        "enum { SYS_FIRST = 0, SYS_LAST = one };",
        "enum { SYS_FIRST = 0, SYS_LAST };",
        "enum { SYS_FIRST = 0",
        "enum { FIRST = 0 };",
    ):
        try:
            syscall_enum.parse_syscall_table(unparseable, source=source)
        except syscall_enum.EnumParseError:
            continue
        raise AssertionError(f"parser accepted unparseable enum: {unparseable!r}")


def check_production_layout(repository: Path) -> None:
    source = repository / "kernel" / "src"
    ids = kernel_syscalls(repository)

    # A source file normally defines exactly one handler and is named after it.
    # epoll's handlers share one file's state, so a multi-handler file is
    # allowed only when it is listed here with its exact handler set - any new
    # one fails closed until a policy is chosen for it.
    multi_handler_sources = {
        "fs/syscalls/epoll.cpp": {
            "epoll_create1",
            "epoll_ctl",
            "epoll_wait",
            "epoll_pwait",
        },
        "proc/syscalls/memory/mlock.cpp": {
            "mlock",
            "munlock",
        },
        "proc/syscalls/memory/mlockall.cpp": {
            "mlockall",
            "munlockall",
        },
    }

    handler_files: list[Path] = []
    seen_ids: list[int] = []
    for path in source.glob("*/syscalls/**/*.cpp"):
        text = path.read_text()
        matches = list(
            re.finditer(
                r"struct ([a-z_0-9]+)\s*:\s*sys::syscall_handler<\s*\1\s*,\s*"
                r"(?:sys::syscall_id::([a-z_0-9]+)|"
                r"static_cast<sys::syscall_id>\((\d+)\))\s*,\s*"
                r"sys::syscall_mode::(sync|async)",
                text,
            )
        )
        if not matches:
            continue
        owner = re.search(r"namespace astia::([\w:]+)::syscalls\s*\{", text)
        assert owner is not None, f"handler outside a syscalls namespace: {path}"
        assert owner.group(1).split("::")[0] == path.parts[path.parts.index("src") + 1]
        names = [match.group(1) for match in matches]
        relative = path.relative_to(source).as_posix()
        if len(names) == 1:
            assert path.stem == names[0], f"noncanonical syscall source name: {path}"
        else:
            assert relative in multi_handler_sources, (
                f"multi-syscall source must be allowlisted: {path}"
            )
            assert set(names) == multi_handler_sources[relative], path
        assert "/// ABI ID:" not in text
        assert "/// Sync/async mode:" not in text
        for match in matches:
            name, id_name, numeric_id, mode = match.groups()
            syscall_id = int(numeric_id) if numeric_id else ids[id_name]
            seen_ids.append(syscall_id)
            handler_files.append(path)
            handler = text.split("struct " + name, 1)[1].split("};", 1)[0]
            if mode == "async":
                assert name in {
                    "execve",
                    "fork",
                    "spawnve",
                    "munmap",
                    "mprotect",
                    "mmap",
                    "msync",
                    "mount",
                    "unmount",
                    "shm_open",
                    "shm_unlink",
                    "thread_join",
                    "waitpid",
                    "futex",
                    "sigsuspend",
                    "sigwait",
                    "sigtimedwait",
                    "dlmap",
                    "epoll_wait",
                    "epoll_pwait",
                    "modopen",
                    "modclose",
                    "chdir",
                    "chroot",
                    "fchdir",
                    "pivot_root",
                }, (
                    f"unexpected async production wrapper: {path}"
                )
                assert re.search(r"static\s+core::task<i64>\s+invoke\s*\(", handler)
            else:
                assert re.search(r"static\s+i64\s+invoke\s*\(", handler)
            assert "sys::syscall_context" not in handler
            assert f"syscall_mode::{mode}" in handler
            assert "co_return sys::invoke_sync" not in handler
    assert len(handler_files) == 99
    assert len(set(handler_files)) == 94
    assert sorted(seen_ids) == list(range(99))
    assert not (source / "net" / "syscalls").exists()
    assert all("syscalls" in path.parts for path in handler_files)
    assert not any("aio" in path.parts or "operation" in path.name for path in handler_files)
    assert not any("syscall_handler<" in path.read_text() for path in source.glob("*/syscalls/**/*.hpp"))
    shared_headers = {
        path.relative_to(source).as_posix()
        for path in source.glob("*/syscalls/**/*.hpp")
    }
    assert shared_headers == {
        "dl/syscalls/dlmap_unwind.hpp",
        "proc/syscalls/ipc/shm_common.hpp",
        "proc/syscalls/itimer_common.hpp",
        "proc/syscalls/memory/memory_advice.hpp",
        "proc/syscalls/memory/memory_range.hpp",
        "proc/syscalls/process/argv.hpp",
        "proc/syscalls/process/path_staging.hpp",
        "proc/syscalls/signal/signal_mask_guard.hpp",
        "proc/syscalls/signal/signal_park.hpp",
        "proc/syscalls/signal_send.hpp",
        "proc/syscalls/thread/thread_create_common.hpp",
    }
    invoke_sync_files = {
        path.relative_to(source).as_posix()
        for path in source.rglob("*.cpp")
        if "invoke_sync<" in path.read_text()
    }
    assert invoke_sync_files == set()
    assert not any(
        "invoke_sync" in path.read_text()
        for pattern in ("*.cpp", "*.hpp")
        for path in source.rglob(pattern)
    )
    direct_handler = (source / "proc/syscalls/getpid.cpp").read_text()
    assert "raw_id(process->pid())" in direct_handler
    io_setup = (source / "fs/syscalls/io_setup.cpp").read_text()
    assert re.search(r"user_ptr<astia_rings\*>\s+out", io_setup)
    futex = (source / "proc/syscalls/ipc/futex.cpp").read_text()
    assert re.search(r"user_ptr<astia_timespec>\s+timeout", futex)
    for path in source.rglob("*.cpp"):
        assert "register_syscall" not in path.read_text()
        assert "register_syscalls" not in path.read_text()
        assert "legacy_dispatch" not in path.read_text()


def check_documented_abi(repository: Path, entries: dict[str, int]) -> None:
    numbers = sorted(entries.values())
    assert numbers == list(range(len(entries)))
    highest = numbers[-1]
    count = len(entries)

    prototype = (repository / "docs" / "7" / "syscall.md").read_text()
    match = re.search(r"contiguous 0[–-](\d+)[^\d]*?(\d+) numbers", prototype)
    assert match is not None, "prototype must state the contiguous public ID range"
    assert int(match.group(1)) == highest, "prototype range must end at the ABI's highest ID"
    assert int(match.group(2)) == count, "prototype range must match the ABI's entry count"

    match = re.search(r"`uname` is ID (\d+)", prototype)
    assert match is not None, "prototype must state the uname ID"
    assert int(match.group(1)) == entries["UNAME"]

    match = re.search(
        r"resumes at (\d+) \(`([a-z_]+)`\) and ends at (\d+) \(`([a-z_]+)`\)",
        prototype,
    )
    assert match is not None, "prototype must state the append-only tail"
    first_id, first_name, last_id, last_name = match.groups()
    assert int(first_id) == entries[first_name.upper()]
    assert int(last_id) == entries[last_name.upper()]

    match = re.search(r"\b(\d+)\s+is the next available public ID", prototype)
    assert match is not None, "prototype must state the next available ID"
    assert int(match.group(1)) == highest + 1

    readme = (repository / "frontend" / "README.md").read_text()
    match = re.search(
        r"all (\d+) canonical syscall IDs \(0-(\d+), with `uname` at (\d+)\)",
        readme,
    )
    assert match is not None, "frontend README must state the canonical syscall count"
    assert int(match.group(1)) == count
    assert int(match.group(2)) == highest
    assert int(match.group(3)) == entries["UNAME"]


def check_public_abi(repository: Path) -> None:
    abi_path = repository / "kernel" / "include" / "astia" / "api" / "syscalls.h"
    entries = {
        name: value
        for value, name in syscall_enum.parse_syscall_table(
            abi_path.read_text(), source=str(abi_path)
        )
    }
    kernel = kernel_syscalls(repository)
    assert entries == {name.upper(): value for name, value in kernel.items()}, (
        "kernel syscall_id and the public ABI must define the same syscalls: "
        f"kernel-only {sorted(set(kernel) - {name.lower() for name in entries})}, "
        f"abi-only {sorted({name.lower() for name in entries} - set(kernel))}"
    )
    assert len(entries) == 99
    assert sorted(entries.values()) == list(range(99))
    assert entries["POWER"] == 79
    assert entries["FCHDIR"] == 69
    assert entries["UNAME"] == 70
    assert not {
        "SOCKET", "SOCKETPAIR", "BIND", "CONNECT", "LISTEN", "ACCEPT", "SEND",
        "RECV", "SENDTO", "RECVFROM", "SHUTDOWN", "GETSOCKOPT", "READ", "WRITE",
    } & entries.keys()
    check_documented_abi(repository, entries)


def check_no_syscall_man_blocks(repository: Path) -> None:
    source = repository / "kernel" / "src"
    # Only the legacy inline man format `/// name - text` is a stale block:
    # plain `///` prose in a syscall source documents internals (epoll's
    # shared file state) and belongs in the kernel, not the manuals.
    block = re.compile(r"(?m)^[ \t]*///[ \t]*([a-z_0-9]+)[ \t]+-[ \t]+")
    documented: list[str] = []
    for path in source.rglob("*.cpp"):
        if "syscalls" not in path.parts:
            continue
        if block.search(path.read_text()):
            documented.append(path.relative_to(repository).as_posix())
    assert documented == [], f"stale syscall documentation blocks: {documented}"
    for path in source.rglob("*.hpp"):
        if "syscalls" in path.parts:
            assert not block.search(path.read_text()), path.relative_to(repository)


def main() -> int:
    repository = Path(__file__).resolve().parents[2]
    generator = repository / "tools/man/generate.py"
    if sys.argv[1:] == ["--abi-only"]:
        check_public_abi(repository)
        return 0
    check_enum_parser()
    check_production_layout(repository)
    check_public_abi(repository)
    check_no_syscall_man_blocks(repository)
    with tempfile.TemporaryDirectory(dir=repository) as directory:
        root = Path(directory)
        output = root / "man"
        export = root / "section2"
        subprocess.run(
            [
                sys.executable,
                str(generator),
                str(repository / "kernel/src"),
                str(output),
                "--docs",
                str(repository / "docs"),
                "--export-section2",
                str(export),
            ],
            check=True,
            cwd=repository,
        )
        index = (output / "index.html").read_text()
        assert "MAN 2 - SYSTEM CALLS" in index
        assert "MAN 7 - OVERVIEWS" in index
        abi = (repository / "kernel/include/astia/api/syscalls.h").read_text()
        public_names = {
            name.lower()
            for name in re.findall(r"\bSYS_([A-Z][A-Z0-9_]*)\b", abi)
        }
        assert len(public_names) == 99
        for name in public_names:
            page = output / f"{name}.2.html"
            assert page.is_file(), name
            assert f"{name}(2)" in page.read_text()
        for name in ("aio", "alarm", "exec", "rcu", "sigtimedwait", "spawnve", "task"):
            assert (output / f"{name}.7.html").is_file(), name
        assert "FUTEX_WAIT blocks while the word equals value." in (
            output / "futex.2.html"
        ).read_text()
        assert not any(path.name.startswith("aarch64") for path in output.iterdir())
        manifest = json.loads((export / "manifest.json").read_text())
        assert manifest["count"] == 99
        assert [page["id"] for page in manifest["pages"]] == list(range(99))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

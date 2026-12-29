import errno
import io
import json
import os
import re
import shutil
import signal
import socket
import stat
import subprocess
import sys
import tempfile
import unittest
import warnings
from collections import Counter
from html.parser import HTMLParser
from pathlib import Path
from contextlib import redirect_stderr
from unittest.mock import patch

TOOLS_MAN = Path(__file__).resolve().parent
REPO_ROOT = TOOLS_MAN.parents[1]
ABI_HEADER = REPO_ROOT / "kernel/include/astia/api/syscalls.h"
LIBC_ROOT = REPO_ROOT / "libc"
sys.path.insert(0, str(TOOLS_MAN))

import docs_manifest
import generate


class GenerateTest(unittest.TestCase):
    EXPECTED_SOURCES = {
        'io_setup': 'kernel/src/fs/syscalls/io_setup.cpp',
        'io_destroy': 'kernel/src/fs/syscalls/io_destroy.cpp',
        'io_submit': 'kernel/src/fs/syscalls/io_submit.cpp',
        'io_register': 'kernel/src/fs/syscalls/io_register.cpp',
        'mmap': 'kernel/src/proc/syscalls/memory/mmap.cpp',
        'munmap': 'kernel/src/proc/syscalls/memory/munmap.cpp',
        'mprotect': 'kernel/include/astia/api/syscalls.h',
        'clock_gettime': 'kernel/include/astia/api/syscalls.h',
        'exit': 'kernel/src/proc/syscalls/process/exit.cpp',
        'yield': 'kernel/src/proc/syscalls/thread/yield.cpp',
        'getpid': 'kernel/src/proc/syscalls/getpid.cpp',
        'gettid': 'kernel/src/proc/syscalls/gettid.cpp',
        'futex': 'kernel/src/proc/syscalls/ipc/futex.cpp',
        'waitpid': 'kernel/include/astia/api/syscalls.h',
        'spawnve': 'kernel/src/proc/syscalls/process/spawnve.cpp',
        'fork': 'kernel/src/proc/syscalls/process/fork.cpp',
        'thread_create': 'kernel/src/proc/syscalls/thread/thread_create.cpp',
        'thread_exit': 'kernel/src/proc/syscalls/thread/thread_exit.cpp',
        'thread_join': 'kernel/src/proc/syscalls/thread/thread_join.cpp',
        'thread_detach': 'kernel/src/proc/syscalls/thread/thread_detach.cpp',
        'kill': 'kernel/src/proc/syscalls/kill.cpp',
        'sigaction': 'kernel/src/proc/syscalls/signal/sigaction.cpp',
        'sigprocmask': 'kernel/src/proc/syscalls/signal/sigprocmask.cpp',
        'thread_create2': 'kernel/src/proc/syscalls/thread/thread_create2.cpp',
        'execve': 'libc/src/sys/unistd.c',
        'sigsuspend': 'libc/src/process/signal.c',
        'getpgrp': 'kernel/src/proc/syscalls/getpgrp.cpp',
        'setpgid': 'kernel/src/proc/syscalls/setpgid.cpp',
        'setsid': 'kernel/src/proc/syscalls/setsid.cpp',
        'sigreturn': 'kernel/src/proc/syscalls/signal/sigreturn.cpp',
        'chdir': 'kernel/src/proc/syscalls/process/chdir.cpp',
        'getcwd': 'kernel/src/proc/syscalls/process/getcwd.cpp',
        'getuid': 'kernel/include/astia/api/syscalls.h',
        'geteuid': 'kernel/include/astia/api/syscalls.h',
        'getgid': 'kernel/include/astia/api/syscalls.h',
        'getegid': 'kernel/include/astia/api/syscalls.h',
        'setuid': 'kernel/src/proc/process.hpp',
        'seteuid': 'kernel/src/proc/process.hpp',
        'setgid': 'kernel/src/proc/process.hpp',
        'setegid': 'kernel/src/proc/process.hpp',
        'setreuid': 'kernel/src/proc/process.hpp',
        'setregid': 'kernel/src/proc/process.hpp',
        'setresuid': 'kernel/src/proc/process.hpp',
        'setresgid': 'kernel/src/proc/process.hpp',
        'getgroups': 'kernel/src/proc/process.hpp',
        'setgroups': 'kernel/src/proc/process.hpp',
        'process_snapshot': 'kernel/src/proc/proc.cpp',
        'getsid': 'kernel/src/proc/proc.cpp',
        'unmount': 'kernel/src/fs/syscalls/unmount.cpp',
        'mount': 'kernel/src/fs/syscalls/mount.cpp',
        'getrlimit': 'kernel/include/astia/api/syscalls.h',
        'setrlimit': 'kernel/include/astia/api/syscalls.h',
        'sigwait': 'kernel/include/astia/api/syscalls.h',
        'sigaltstack': 'kernel/include/astia/api/syscalls.h',
        'getpgid': 'kernel/src/proc/syscalls/getpgid.cpp',
        'getppid': 'kernel/src/proc/syscalls/getppid.cpp',
        'thread_cancel': 'kernel/include/astia/api/syscalls.h',
        'alarm': 'kernel/src/proc/syscalls/alarm.cpp',
        'thread_create_owned': 'kernel/include/astia/api/syscalls.h',
        'thread_cancel_pending': 'kernel/include/astia/api/syscalls.h',
        'thread_exists': 'kernel/include/astia/api/syscalls.h',
        'thread_kill': 'kernel/include/astia/api/syscalls.h',
        'sigpending': 'kernel/include/astia/api/syscalls.h',
        'sigtimedwait': 'kernel/include/astia/api/syscalls.h',
        'clock_getres': 'kernel/include/astia/api/syscalls.h',
        'thread_getattr': 'kernel/include/astia/api/syscalls.h',
        'msync': 'kernel/include/astia/api/syscalls.h',
        'lseek': 'kernel/include/astia/api/syscalls.h',
        'umask': 'kernel/include/astia/api/syscalls.h',
        'shm_open': 'kernel/include/astia/api/syscalls.h',
        'shm_unlink': 'kernel/include/astia/api/syscalls.h',
        'fchdir': 'kernel/include/astia/api/syscalls.h',
        'uname': 'kernel/src/proc/syscalls/process/uname.cpp',
        'dlmap': 'kernel/src/dl/syscalls/dlmap.cpp',
        'dlunmap': 'kernel/src/dl/syscalls/dlunmap.cpp',
        'modopen': 'kernel/src/mod/syscalls/modopen.cpp',
        'modls': 'kernel/src/mod/syscalls/modls.cpp',
        'modstat': 'kernel/src/mod/syscalls/modstat.cpp',
        'modclose': 'kernel/src/mod/syscalls/modclose.cpp',
        'getrandom': 'kernel/src/proc/syscalls/getrandom.cpp',
        'chroot': 'kernel/src/proc/syscalls/process/chroot.cpp',
        'power': 'kernel/src/proc/syscalls/power.cpp',
        'thread_count': 'kernel/include/astia/api/syscalls.h',
        'times': 'kernel/include/astia/api/syscalls.h',
        'setitimer': 'kernel/src/proc/syscalls/setitimer.cpp',
        'getitimer': 'kernel/src/proc/syscalls/getitimer.cpp',
        'pivot_root': 'kernel/src/proc/syscalls/process/pivot_root.cpp',
        'epoll_create1': 'kernel/src/fs/syscalls/epoll.cpp',
        'epoll_ctl': 'kernel/src/fs/syscalls/epoll.cpp',
        'epoll_wait': 'kernel/src/fs/syscalls/epoll.cpp',
        'epoll_pwait': 'kernel/src/fs/syscalls/epoll.cpp',
        'clock_settime': 'kernel/src/sys/syscalls/clock_settime.cpp',
        'mlock': 'kernel/src/proc/syscalls/memory/mlock.cpp',
        'munlock': 'kernel/src/proc/syscalls/memory/mlock.cpp',
        'mlockall': 'kernel/src/proc/syscalls/memory/mlockall.cpp',
        'munlockall': 'kernel/src/proc/syscalls/memory/mlockall.cpp',
        'madvise': 'kernel/src/proc/syscalls/memory/madvise.cpp',
        'sigqueue': 'kernel/src/proc/syscalls/signal/sigqueue.cpp',
        'sysctl': 'kernel/src/sys/syscalls/sysctl.cpp',
    }
    EXPECTED_TAXONOMY = {
        'io_setup': ('fs', 'fs'),
        'io_destroy': ('fs', 'fs'),
        'io_submit': ('fs', 'fs'),
        'io_register': ('fs', 'fs'),
        'mmap': ('proc', 'memory'),
        'munmap': ('proc', 'memory'),
        'mprotect': ('abi', 'abi'),
        'clock_gettime': ('abi', 'abi'),
        'exit': ('proc', 'process'),
        'yield': ('proc', 'thread'),
        'getpid': ('proc', 'core'),
        'gettid': ('proc', 'core'),
        'futex': ('proc', 'ipc'),
        'waitpid': ('proc', 'process'),
        'spawnve': ('proc', 'process'),
        'fork': ('proc', 'process'),
        'thread_create': ('proc', 'thread'),
        'thread_exit': ('proc', 'thread'),
        'thread_join': ('proc', 'thread'),
        'thread_detach': ('proc', 'thread'),
        'kill': ('proc', 'core'),
        'sigaction': ('proc', 'signal'),
        'sigprocmask': ('proc', 'signal'),
        'thread_create2': ('proc', 'thread'),
        'execve': ('proc', 'process'),
        'sigsuspend': ('proc', 'signal'),
        'getpgrp': ('proc', 'core'),
        'setpgid': ('proc', 'core'),
        'setsid': ('proc', 'core'),
        'sigreturn': ('proc', 'signal'),
        'chdir': ('proc', 'process'),
        'getcwd': ('proc', 'process'),
        'getuid': ('abi', 'abi'),
        'geteuid': ('abi', 'abi'),
        'getgid': ('abi', 'abi'),
        'getegid': ('abi', 'abi'),
        'setuid': ('proc', 'process'),
        'seteuid': ('proc', 'process'),
        'setgid': ('proc', 'process'),
        'setegid': ('proc', 'process'),
        'setreuid': ('proc', 'process'),
        'setregid': ('proc', 'process'),
        'setresuid': ('proc', 'process'),
        'setresgid': ('proc', 'process'),
        'getgroups': ('proc', 'process'),
        'setgroups': ('proc', 'process'),
        'process_snapshot': ('proc', 'process'),
        'getsid': ('proc', 'process'),
        'unmount': ('fs', 'fs'),
        'mount': ('fs', 'fs'),
        'getrlimit': ('abi', 'abi'),
        'setrlimit': ('abi', 'abi'),
        'sigwait': ('abi', 'abi'),
        'sigaltstack': ('abi', 'abi'),
        'getpgid': ('proc', 'core'),
        'getppid': ('proc', 'core'),
        'thread_cancel': ('abi', 'abi'),
        'alarm': ('proc', 'core'),
        'thread_create_owned': ('abi', 'abi'),
        'thread_cancel_pending': ('abi', 'abi'),
        'thread_exists': ('abi', 'abi'),
        'thread_kill': ('abi', 'abi'),
        'sigpending': ('abi', 'abi'),
        'sigtimedwait': ('abi', 'abi'),
        'clock_getres': ('abi', 'abi'),
        'thread_getattr': ('abi', 'abi'),
        'msync': ('abi', 'abi'),
        'lseek': ('abi', 'abi'),
        'umask': ('abi', 'abi'),
        'shm_open': ('abi', 'abi'),
        'shm_unlink': ('abi', 'abi'),
        'fchdir': ('abi', 'abi'),
        'uname': ('proc', 'process'),
        'dlmap': ('dl', 'dl'), 'dlunmap': ('dl', 'dl'),
        'modopen': ('mod', 'mod'), 'modls': ('mod', 'mod'),
        'modstat': ('mod', 'mod'), 'modclose': ('mod', 'mod'),
        'getrandom': ('proc', 'core'),
        'chroot': ('proc', 'process'),
        'power': ('proc', 'core'),
        'thread_count': ('abi', 'abi'),
        'times': ('proc', 'process'),
        'setitimer': ('proc', 'core'),
        'getitimer': ('proc', 'core'),
        'pivot_root': ('proc', 'process'),
        'epoll_create1': ('fs', 'fs'),
        'epoll_ctl': ('fs', 'fs'),
        'epoll_wait': ('fs', 'fs'),
        'epoll_pwait': ('fs', 'fs'),
        'clock_settime': ('abi', 'abi'),
        'mlock': ('proc', 'memory'),
        'munlock': ('proc', 'memory'),
        'mlockall': ('proc', 'memory'),
        'munlockall': ('proc', 'memory'),
        'madvise': ('proc', 'memory'),
        'sigqueue': ('proc', 'signal'),
        'sysctl': ('abi', 'abi'),
    }
    EXPECTED_SHARED_SOURCES = {
        'kernel/include/astia/api/syscalls.h': 28,
        'kernel/src/fs/syscalls/epoll.cpp': 4,
        'kernel/src/proc/process.hpp': 10,
        'kernel/src/proc/proc.cpp': 2,
        'kernel/src/proc/syscalls/memory/mlock.cpp': 2,
        'kernel/src/proc/syscalls/memory/mlockall.cpp': 2,
    }
    EXPECTED_SECTION7 = {
        'aio': ('docs-aio-7', ('docs-7-aio', 'docs-async-audit'), 'docs/7/aio.md'),
        'alarm': ('docs-alarm-7', ('docs-7-alarm',), 'docs/7/alarm.md'),
        'exec': ('docs-exec-7', ('docs-7-exec',), 'docs/7/exec.md'),
        'rcu': ('docs-rcu-7', ('docs-7-rcu',), 'docs/7/rcu.md'),
        'sigtimedwait': ('docs-sigtimedwait-7', ('docs-7-sigtimedwait',), 'docs/7/sigtimedwait.md'),
        'spawnve': ('docs-spawnve-7', ('docs-7-spawnve',), 'docs/7/spawnve.md'),
        'task': ('docs-task-7', ('docs-7-task',), 'docs/7/task.md'),
        'acpi': ('docs-acpi-7', ('docs-7-acpi', 'docs-acpi'), 'docs/7/acpi.md'),
        'architecture': (
            'docs-architecture-7',
            ('docs-7-architecture', 'docs-architecture-boundaries', 'docs-architecture-includes'),
            'docs/7/architecture.md',
        ),
        'limits': ('docs-limits-7', ('docs-7-limits', 'docs-constant-audit'), 'docs/7/limits.md'),
        'ext4': ('docs-ext4-7', ('docs-7-ext4', 'docs-ext4-kmod-design'), 'docs/7/ext4.md'),
        'initrd': ('docs-initrd-7', ('docs-7-initrd', 'docs-initrd-format'), 'docs/7/initrd.md'),
        'input': ('docs-input-7', ('docs-7-input',), 'docs/7/input.md'),
        'module': (
            'docs-module-7',
            ('docs-7-module', 'docs-module-abi', 'docs-module-abi-inventory'),
            'docs/7/module.md',
        ),
        'net': ('docs-net-7', ('docs-7-net', 'docs-net-subsystem'), 'docs/7/net.md'),
        'pci': ('docs-pci-7', ('docs-7-pci', 'docs-pci-mmio'), 'docs/7/pci.md'),
        'semaphore': ('docs-semaphore-7', ('docs-7-semaphore', 'docs-semaphore'), 'docs/7/semaphore.md'),
        'signals': ('docs-signals-7', ('docs-7-signals', 'docs-signals'), 'docs/7/signals.md'),
        'strings': ('docs-strings-7', ('docs-7-strings', 'docs-strings'), 'docs/7/strings.md'),
        'syscall': ('docs-syscall-7', ('docs-7-syscall', 'docs-syscall-handler-prototype'), 'docs/7/syscall.md'),
        'tty': ('docs-tty-7', ('docs-7-tty', 'docs-tty-tiocsti', 'docs-virtual-ttv0'), 'docs/7/tty.md'),
        'versioning': ('docs-versioning-7', ('docs-7-versioning', 'docs-versioning'), 'docs/7/versioning.md'),
    }

    def test_public_abi_prototypes_are_c_syntax(self):
        prototypes = generate.public_abi_prototypes(ABI_HEADER)
        self.assertEqual(prototypes["sigwait"], "long astia_sigwait(const astia_sigset_t* set, int32_t* signal);")
        self.assertEqual(prototypes["alarm"], "long astia_alarm(uint32_t seconds);")
        self.assertEqual(prototypes["io_submit"], "long astia_io_submit(astia_rings* ring, uint32_t to_submit);")
        for prototype in prototypes.values():
            self.assertTrue(prototype.endswith(";"))

    def test_authored_section2_metadata_is_exact(self):
        docs = docs_manifest.load_authored_docs(REPO_ROOT)
        canonical = generate.syscall_abi(ABI_HEADER)
        handlers = docs_manifest.canonical_handlers(REPO_ROOT)
        self.assertEqual([(page["id"], page["name"]) for page in docs.section2], canonical)
        self.assertEqual(docs.section2[0]["id"], 0)
        self.assertEqual(docs.section2[-1]["id"], 98)
        slugs = [page["slug"] for page in docs.section2]
        self.assertEqual(len(slugs), len(set(slugs)))
        for page in docs.section2:
            name = page["name"]
            subsystem, category = self.EXPECTED_TAXONOMY[name]
            suffix = f"{category}/{name}.md" if subsystem == "proc" else f"{name}.md"
            expected_path = f"docs/2/{subsystem}/{suffix}"
            self.assertEqual(page["slug"], f"syscall-{page['id']}-{name.replace('_', '-')}")
            self.assertEqual(page["title"], f"{name}(2)")
            self.assertEqual(page["source"], self.EXPECTED_SOURCES[name])
            self.assertEqual(page["subsystem"], subsystem)
            self.assertEqual(page["category"], category)
            self.assertEqual(page["sourcePath"], expected_path)
            self.assertEqual(page["synopsisKind"], "raw" if name == "sigreturn" else "public")
            self.assertEqual((REPO_ROOT / page["source"]).is_file(), True, page["source"])
            self.assertEqual((REPO_ROOT / page["sourcePath"]).is_file(), True, page["sourcePath"])
            self.assertIn(name, handlers)
            if subsystem == "proc":
                relative = handlers[name].relative_to(REPO_ROOT / "kernel/src/proc/syscalls")
                expected_category = "core" if len(relative.parts) == 1 else relative.parts[0]
                self.assertEqual(category, expected_category)
        self.assertEqual(
            sorted(page["name"] for page in docs.section2 if page["synopsisKind"] == "raw"),
            ["sigreturn"],
        )

    def test_authored_section2_synopses_match_abi_and_wrappers(self):
        docs = docs_manifest.load_authored_docs(REPO_ROOT)
        prototypes = generate.public_abi_prototypes(ABI_HEADER)
        special = {
            "execve": "int execve(const char* path, char* const argv[], char* const envp[]);",
            "sigsuspend": "int sigsuspend(const sigset_t* mask);",
            "waitpid": "long astia_waitpid_options(int32_t pid, int32_t* status, uint32_t options);",
        }
        for page in docs.section2:
            name = page["name"]
            if name == "sigreturn":
                self.assertEqual(page["synopsis"], docs_manifest.RAW_SYNOPSIS)
            else:
                self.assertEqual(page["synopsis"], special.get(name, prototypes.get(name)), name)

    def test_authored_markdown_presence_and_structure(self):
        docs = docs_manifest.load_authored_docs(REPO_ROOT)
        for page in docs.section2:
            text = (REPO_ROOT / page["sourcePath"]).read_text()
            self.assertTrue(text.startswith(f"# {page['name']}(2)\n"))
            self.assertIn("## SYNOPSIS", text)
            self.assertIn("## DESCRIPTION", text)
            self.assertIn(page["synopsis"], text)
        self.assertEqual(
            sorted(
                path.relative_to(REPO_ROOT).as_posix()
                for path in (REPO_ROOT / "docs/2").rglob("*.md")
            ),
            sorted(page["sourcePath"] for page in docs.section2),
        )
        self.assertEqual(list((REPO_ROOT / "docs/2").glob("*.md")), [])

    def test_shared_source_paths_are_exact_and_otherwise_unique(self):
        docs = docs_manifest.load_authored_docs(REPO_ROOT)
        counts = Counter(page["source"] for page in docs.section2)
        shared = {source: count for source, count in counts.items() if count > 1}
        self.assertEqual(shared, self.EXPECTED_SHARED_SOURCES)
        self.assertEqual(set(counts), set(self.EXPECTED_SOURCES.values()))
        self.assertEqual(len(set(self.EXPECTED_SOURCES.values())), 57)
        self.assertEqual(len(docs.section2), 99)

    def test_section7_authored_pages_and_aliases_are_exact(self):
        docs = docs_manifest.load_authored_docs(REPO_ROOT)
        self.assertEqual({page["name"] for page in docs.section7}, set(self.EXPECTED_SECTION7))
        self.assertEqual(sorted(path.name for path in (REPO_ROOT / "docs/7").glob("*.md")), sorted(f"{name}.md" for name in self.EXPECTED_SECTION7))
        seen = set()
        for page in docs.section7:
            slug, aliases, source = self.EXPECTED_SECTION7[page["name"]]
            self.assertEqual(page["section"], 7)
            self.assertEqual(page["kind"], "overview")
            self.assertEqual(page["slug"], slug)
            self.assertEqual(tuple(page["aliases"]), aliases)
            self.assertEqual(page["sourcePath"], source)
            self.assertEqual(page["title"], f'{page["name"]}(7)')
            self.assertNotIn(slug, seen)
            seen.add(slug)
            for alias in aliases:
                self.assertNotIn(alias, seen)
                seen.add(alias)
            self.assertTrue((REPO_ROOT / source).is_file())

    def test_section1_command_metadata_is_exact(self):
        docs = docs_manifest.load_authored_docs(REPO_ROOT)
        self.assertEqual(
            [page["name"] for page in docs.section1],
            list(docs_manifest.SECTION1_NAMES),
        )
        self.assertEqual(len(docs.section1), 32)
        self.assertEqual(len({page["slug"] for page in docs.section1}), 32)
        self.assertEqual(len({page["sourcePath"] for page in docs.section1}), 32)
        generated = (REPO_ROOT / "frontend/src/app/docs/docs.manifest.ts").read_text()
        for page in docs.section1:
            name = page["name"]
            self.assertEqual(page["section"], 1)
            self.assertEqual(page["kind"], "command")
            self.assertEqual(page["slug"], f"docs-{name}-1")
            self.assertEqual(page["aliases"], [f"docs-1-{name}"])
            self.assertEqual(page["title"], f"{name}(1)")
            self.assertEqual(page["sourcePath"], f"docs/1/{name}.md")
            expected_source = (
                "daemond/daemonctl.c"
                if name == "daemonctl"
                else f"utils/coreutils/src/{name}.c"
            )
            self.assertEqual(page["source"], expected_source)
            self.assertTrue((REPO_ROOT / page["source"]).is_file())
            text = (REPO_ROOT / page["sourcePath"]).read_text()
            self.assertTrue(text.startswith(f"# {name}(1)\n"))
            self.assertIn("## NAME", text)
            self.assertIn("## SYNOPSIS", text)
            self.assertIn("## DESCRIPTION", text)
            self.assertNotIn(text.strip(), generated)
        self.assertFalse((REPO_ROOT / "docs/1/coreutils.md").exists())

    def test_generator_emits_section1_command_pages(self):
        with tempfile.TemporaryDirectory(dir=REPO_ROOT) as temporary:
            root = Path(temporary)
            site = root / "site"
            subprocess.run(
                [
                    sys.executable,
                    str(TOOLS_MAN / "generate.py"),
                    str(REPO_ROOT / "kernel/src"),
                    str(site),
                    "--docs",
                    str(REPO_ROOT / "docs"),
                ],
                cwd=REPO_ROOT,
                check=True,
            )
            for name in docs_manifest.SECTION1_NAMES:
                self.assertTrue((site / f"{name}.1.html").is_file(), name)
            index = (site / "index.html").read_text()
            self.assertIn("MAN 1 - COMMANDS", index)
            self.assertIn("href='basename.1.html'", index)
            self.assertIn("href='daemonctl.1.html'", index)

    def test_migration_contains_only_section2_section7_and_metadata(self):
        docs = docs_manifest.load_authored_docs(REPO_ROOT)
        authored = {
            path.relative_to(REPO_ROOT).as_posix()
            for path in (REPO_ROOT / "docs/2").rglob("*")
            if path.is_file()
        }
        overviews = {path.name for path in (REPO_ROOT / "docs/7").glob("*")}
        self.assertEqual(authored, {page["sourcePath"] for page in docs.section2})
        self.assertEqual(overviews, {f"{page['name']}.md" for page in docs.section7})
        names = {path.name for path in (REPO_ROOT / "docs/2").rglob("*.md")}
        for name in ("aarch64-virt-boot", "README", "ctest", "module-abi", "architecture-boundaries"):
            self.assertNotIn(f"{name}.md", names)
        self.assertEqual(len(generate.libc_pages()), 70)
        self.assertTrue(all(section == 3 for _, _, _, section in generate.libc_pages()))
        libc_names = {name for name, _, _, _ in generate.libc_pages()}
        self.assertEqual(len(libc_names), 70)
        self.assertEqual(
            {page["name"] for page in docs.section2},
            {name for _, name in generate.syscall_abi(ABI_HEADER)},
        )

    def test_docs2_taxonomy_directories_and_counts_are_exact(self):
        docs = docs_manifest.load_authored_docs(REPO_ROOT)
        counts = Counter((page["subsystem"], page["category"]) for page in docs.section2)
        self.assertEqual(
            counts,
            Counter({
                ("abi", "abi"): 28,
                ("dl", "dl"): 2,
                ("mod", "mod"): 4,
                ("fs", "fs"): 10,
                ("proc", "core"): 13,
                ("proc", "ipc"): 1,
                ("proc", "memory"): 7,
                ("proc", "process"): 23,
                ("proc", "signal"): 5,
                ("proc", "thread"): 6,
            }),
        )
        directories = {
            path.relative_to(REPO_ROOT / "docs/2").as_posix()
            for path in (REPO_ROOT / "docs/2").rglob("*")
            if path.is_dir()
        }
        self.assertEqual(
            directories,
            {
                "abi",
                "dl",
                "fs",
                "mod",
                "proc",
                "proc/core",
                "proc/ipc",
                "proc/memory",
                "proc/process",
                "proc/signal",
                "proc/thread",
            },
        )
        self.assertEqual(len({page["sourcePath"] for page in docs.section2}), 99)

    def test_manifest_has_no_markdown_bodies(self):
        manifest = json.loads((REPO_ROOT / "docs/manifest.json").read_text())
        serialized = json.dumps(manifest)
        self.assertNotIn('"content"', serialized)
        for page in manifest["section1"]["pages"]:
            self.assertNotIn("markdown", page)
            self.assertNotIn("content", page)
        for page in manifest["section2"]["pages"]:
            self.assertNotIn("markdown", page)
        for page in manifest["section7"]["pages"]:
            self.assertNotIn("markdown", page)
        generated = (REPO_ROOT / "frontend/src/app/docs/docs.manifest.ts").read_text()
        self.assertNotRegex(generated, r"\bcontent\s*:")
        self.assertNotIn("# io_setup(2)", generated)
        for page in docs_manifest.load_authored_docs(REPO_ROOT).section2:
            body = (REPO_ROOT / page["sourcePath"]).read_text()
            self.assertNotIn(body.strip(), generated)

    def test_handler_documentation_blocks_are_removed(self):
        # Only the legacy inline man format is forbidden: plain /// prose in a
        # syscall source documents internals (epoll's shared file state).
        block = re.compile(r"(?m)^[ \t]*///[ \t]*([a-z_0-9]+)[ \t]+-[ \t]+")
        for path in (REPO_ROOT / "kernel/src").glob("*/syscalls/**/*.cpp"):
            self.assertIsNone(block.search(path.read_text()), path)
        for path in (REPO_ROOT / "kernel/src").glob("*/syscalls/**/*.hpp"):
            self.assertIsNone(block.search(path.read_text()), path)

    def test_execve_waitpid_and_sigsuspend_semantics(self):
        execve = (REPO_ROOT / "docs/2/proc/process/execve.md").read_text()
        self.assertIn("-1 and sets errno", execve)
        self.assertIn("FD_CLOEXEC", execve)
        self.assertIn("null path returns EINVAL", execve)
        self.assertIn("ENAMETOOLONG", execve)
        self.assertIn("libc/src/sys/unistd.c", execve)
        self.assertIn("kernel/src/exec/elf/loader/exec.cpp", execve)
        waitpid = (REPO_ROOT / "docs/2/proc/process/waitpid.md").read_text()
        self.assertIn("astia_waitpid_options", waitpid)
        self.assertIn("WNOHANG", waitpid)
        self.assertIn("WUNTRACED", waitpid)
        self.assertIn("WCONTINUED", waitpid)
        self.assertIn("-EAGAIN", waitpid)
        self.assertIn("-EINTR", waitpid)
        self.assertIn("without a wake slot", waitpid)
        self.assertIn("negative errno", waitpid)
        sigsuspend = (REPO_ROOT / "docs/2/proc/signal/sigsuspend.md").read_text()
        self.assertIn("Never returns 0", sigsuspend)
        self.assertIn("errno to EINTR", sigsuspend)
        self.assertIn("EAGAIN", sigsuspend)
        self.assertIn("libc/src/process/signal.c", sigsuspend)

    def test_libc_pages_match_current_lstat_isatty_access_and_chown(self):
        lstat = generate.LIBC_PAGES["lstat"]
        self.assertIn("final component is not followed", lstat[1])
        self.assertIn("STATX_NOFOLLOW", lstat[4])
        self.assertNotIn("alias of stat", " ".join(lstat))

        isatty = generate.LIBC_PAGES["isatty"]
        self.assertIn("TIOCGPGRP", isatty[1])
        self.assertIn("-EBADF", isatty[3])
        self.assertNotIn("0 through 2 and zero", " ".join(isatty))

        access = generate.LIBC_PAGES["access"]
        self.assertIn("real user and group credentials", access[1])
        self.assertIn("supplementary group", access[4])
        self.assertNotIn("Checks whether the effective", " ".join(access))

        chown = generate.LIBC_PAGES["chown"]
        self.assertIn("-EPERM", chown[3])
        self.assertIn("effective UID of zero", chown[4])
        self.assertNotIn("does not reject", " ".join(chown))

    def test_generator_exports_authored_markdown_verbatim(self):
        with tempfile.TemporaryDirectory(dir=REPO_ROOT) as temporary:
            root = Path(temporary)
            subprocess.run(
                [
                    sys.executable,
                    str(TOOLS_MAN / "generate.py"),
                    str(REPO_ROOT / "kernel/src"),
                    str(root / "site"),
                    "--docs",
                    str(REPO_ROOT / "docs"),
                    "--export-section2",
                    str(root / "section2"),
                ],
                cwd=REPO_ROOT,
                check=True,
            )
            manifest = json.loads((root / "section2/manifest.json").read_text())
            docs = docs_manifest.load_authored_docs(REPO_ROOT)
            self.assertEqual(manifest["count"], 99)
            for page in docs.section2:
                exported = (root / "section2" / f"{page['slug']}.md").read_text()
                authored = (REPO_ROOT / page["sourcePath"]).read_text()
                self.assertEqual(exported, authored, page["name"])
            self.assertEqual(len(docs.section7), 22)
            for page in docs.section7:
                self.assertTrue((root / "site" / f"{page['name']}.7.html").is_file())
            pci = (root / "site" / "pci.7.html").read_text()
            self.assertIn('href="acpi.7.html#pci-mcfg-and-ecam"', pci)
            self.assertNotIn('href="acpi.md#pci-mcfg-and-ecam"', pci)
            acpi = (root / "site" / "acpi.7.html").read_text()
            self.assertIn('id="pci-mcfg-and-ecam"', acpi)

    def test_generated_pages_resolve_their_stylesheet(self):
        class StylesheetParser(HTMLParser):
            def __init__(self) -> None:
                super().__init__()
                self.hrefs: list[str] = []

            def handle_starttag(self, tag, attrs):
                values = dict(attrs)
                if tag == "link" and values.get("rel") == "stylesheet":
                    self.hrefs.append(values["href"])

        self.assertEqual(generate.stylesheet_href("index.html"), "nodivia.css")
        self.assertEqual(generate.stylesheet_href("io_setup.2.html"), "nodivia.css")
        self.assertEqual(generate.stylesheet_href("group/page.2.html"), "../nodivia.css")

        with tempfile.TemporaryDirectory(dir=REPO_ROOT) as temporary:
            root = Path(temporary)
            site = root / "site"
            subprocess.run(
                [
                    sys.executable,
                    str(TOOLS_MAN / "generate.py"),
                    str(REPO_ROOT / "kernel/src"),
                    str(site),
                    "--docs",
                    str(REPO_ROOT / "docs"),
                ],
                cwd=REPO_ROOT,
                check=True,
            )
            pages = sorted(site.glob("*.html"))
            self.assertGreater(len(pages), 1)
            for page in pages:
                parser = StylesheetParser()
                parser.feed(page.read_text())
                self.assertTrue(parser.hrefs, page.name)
                for href in parser.hrefs:
                    with self.subTest(page=page.name, href=href):
                        self.assertTrue((page.parent / href).is_file())

    def test_static_man_index_nests_proc_taxonomy_with_exact_counts(self):
        class IndexParser(HTMLParser):
            def __init__(self) -> None:
                super().__init__()
                self.stack: list[str | None] = []
                self.pending: list[str] | None = None
                self.current: str | None = None
                self.parents: dict[str, tuple[str, ...]] = {}
                self.links: dict[str, int] = {}

            def handle_starttag(self, tag, attrs):
                if tag == "section":
                    self.stack.append(None)
                elif tag == "h3":
                    self.pending = []
                elif tag == "li" and self.current is not None:
                    self.links[self.current] += 1

            def handle_data(self, data):
                if self.pending is not None:
                    self.pending.append(data)

            def handle_endtag(self, tag):
                if tag == "h3" and self.pending is not None:
                    name = "".join(self.pending).strip()
                    self.pending = None
                    self.parents[name] = tuple(value for value in self.stack if value)
                    if self.stack:
                        self.stack[-1] = name
                    self.current = name
                    self.links.setdefault(name, 0)
                elif tag == "section" and self.stack:
                    self.stack.pop()

        with tempfile.TemporaryDirectory(dir=REPO_ROOT) as temporary:
            root = Path(temporary)
            subprocess.run(
                [
                    sys.executable,
                    str(TOOLS_MAN / "generate.py"),
                    str(REPO_ROOT / "kernel/src"),
                    str(root / "site"),
                    "--docs",
                    str(REPO_ROOT / "docs"),
                ],
                cwd=REPO_ROOT,
                check=True,
            )
            parser = IndexParser()
            parser.feed((root / "site/index.html").read_text())
            expected = {
                "core": 13,
                "ipc": 1,
                "memory": 7,
                "process": 23,
                "signal": 5,
                "thread": 6,
            }
            for category, count in expected.items():
                self.assertEqual(parser.parents[category], ("proc",), category)
                self.assertEqual(parser.links[category], count, category)
            self.assertEqual(sum(expected.values()), 55)
            self.assertEqual(parser.parents["proc"], ())
            self.assertEqual(parser.parents["fs"], ())
            self.assertEqual(parser.parents["abi"], ())
            self.assertEqual(parser.links["fs"], 10)
            self.assertEqual(parser.links["abi"], 28)
            self.assertEqual(parser.links["mod"], 4)

    def test_export_fallback_source_paths_follow_the_taxonomy_layout(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            export_dir = root / "section2"
            canonical, pages, _ = self._export_pages(count=3)
            sources = {
                (name, 2): REPO_ROOT / "kernel/src/proc/syscalls/getpid.cpp"
                for _, name in canonical
            }
            generate.export_section2(
                export_dir,
                canonical,
                pages,
                sources,
                REPO_ROOT / "kernel/src",
                ABI_HEADER,
                trusted_root=root,
            )
            current = json.loads((export_dir / "manifest.json").read_text())
            self.assertEqual(
                [page["source_path"] for page in current["pages"]],
                [f"docs/2/proc/core/fake_{index}.md" for index in range(3)],
            )
            self.assertEqual(
                {(page["subsystem"], page["category"]) for page in current["pages"]},
                {("proc", "core")},
            )

    def _export_pages(self, count: int = 70, version: str = "old"):
        canonical = [(index, f"fake_{index}") for index in range(count)]
        pages = {
            (name, 2): (
                f"Synopsis:\n    long {name}_{version}(void);\n\n"
                "Description:\n    Synthetic export page.",
                "proc",
            )
            for _, name in canonical
        }
        return canonical, pages, {}

    def test_atomic_output_replaces_symlinks_without_touching_targets(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "man7"
            outside = root / "outside"
            output.mkdir()
            outside.mkdir()
            sentinel = outside / "sentinel.txt"
            sentinel.write_text("sentinel")
            target = outside / "dangling.txt"

            with generate.OutputDirectory.open(output, root) as directory:
                for name in ("nodivia.css", "io_setup.2.html", "index.html"):
                    with self.subTest(name=name):
                        output_file = output / name
                        if output_file.exists() or output_file.is_symlink():
                            output_file.unlink()
                        output_file.symlink_to(sentinel)
                        directory.write_atomic(name, "generated")
                        self.assertEqual(sentinel.read_text(), "sentinel")
                        self.assertFalse(output_file.is_symlink())
                        self.assertEqual(output_file.read_text(), "generated")

                css = output / "nodivia.css"
                if css.exists() or css.is_symlink():
                    css.unlink()
                css.symlink_to(target)
                directory.write_atomic("nodivia.css", "generated")
                self.assertFalse(target.exists())
                self.assertFalse(css.is_symlink())
                self.assertEqual(css.read_text(), "generated")

                for name in ("../escape.html", "..", "."):
                    with self.subTest(name=name):
                        with self.assertRaises(ValueError):
                            directory.write_atomic(name, "escape")
                self.assertFalse((root / "escape.html").exists())

    def test_output_directory_rejects_symlink_components_and_escapes(self):
        with tempfile.TemporaryDirectory() as temporary, tempfile.TemporaryDirectory() as external:
            root = Path(temporary)
            outside = Path(external)
            (root / ".cache").symlink_to(outside)
            linked = root / "linked"
            linked.symlink_to(outside)
            dangling = root / "dangling"
            dangling.symlink_to(root / "missing")

            with self.assertRaises(ValueError):
                generate.OutputDirectory.open(root / ".cache/man7", root)
            with self.assertRaises(ValueError):
                generate.OutputDirectory.open(linked, root)
            with self.assertRaises(ValueError):
                generate.OutputDirectory.open(dangling, root)
            with self.assertRaises(ValueError):
                generate.OutputDirectory.open(outside / "man7", root)
            with self.assertRaises(ValueError):
                generate.export_section2(
                    root / ".cache/section2",
                    [],
                    {},
                    {},
                    REPO_ROOT / "kernel/src",
                    ABI_HEADER,
                    trusted_root=root,
                )

    def test_pinned_output_directory_does_not_follow_a_swapped_path(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "man7"
            outside = root / "outside"
            output.mkdir()
            outside.mkdir()

            with generate.OutputDirectory.open(output, root) as directory:
                original = root / "man7-original"
                output.rename(original)
                output.symlink_to(outside)
                directory.write_atomic("nodivia.css", "pinned")

            self.assertEqual((original / "nodivia.css").read_text(), "pinned")
            self.assertFalse((outside / "nodivia.css").exists())

    def test_man_transaction_preserves_unrelated_files(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "man7"
            with generate.TransactionalDirectory.begin(
                output, root, generate.MAN7_MANIFEST, generate.read_owned_files
            ) as transaction:
                transaction.output.write_atomic("nodivia.css", "old css")
                transaction.output.write_atomic("index.html", "old index")
                transaction.output.write_atomic("old.2.html", "old page")
                transaction.output.write_atomic("keep.2.html", "old keep")
                generate.write_man_manifest(
                    transaction.output,
                    {"nodivia.css", "index.html", "old.2.html", "keep.2.html"},
                )
                transaction.commit()

            (output / "custom.2.html").write_text("custom")
            (output / "architecture-custom.html").write_text("custom")
            (output / "pl").mkdir()
            (output / "pl" / "my-notes.7.html").write_text("notes")
            snapshot = {path.name: path.read_bytes() for path in output.iterdir() if path.is_file()}

            with generate.TransactionalDirectory.begin(
                output, root, generate.MAN7_MANIFEST, generate.read_owned_files
            ) as transaction:
                transaction.output.write_atomic("nodivia.css", "new css")
                transaction.output.write_atomic("index.html", "new index")
                transaction.output.write_atomic("keep.2.html", "new keep")
                generate.write_man_manifest(
                    transaction.output,
                    {"nodivia.css", "index.html", "keep.2.html"},
                )
                transaction.commit()

            self.assertEqual((output / "nodivia.css").read_text(), "new css")
            self.assertEqual((output / "index.html").read_text(), "new index")
            self.assertEqual((output / "keep.2.html").read_text(), "new keep")
            self.assertFalse((output / "old.2.html").exists())
            self.assertEqual((output / "custom.2.html").read_text(), "custom")
            self.assertEqual((output / "architecture-custom.html").read_text(), "custom")
            self.assertEqual((output / "pl" / "my-notes.7.html").read_text(), "notes")
            self.assertEqual(
                json.loads((output / generate.MAN7_MANIFEST).read_text()),
                {"files": ["index.html", "keep.2.html", "nodivia.css"]},
            )

    def test_man_transaction_does_not_traverse_symlink_directories(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "man7"
            outside = root / "outside"
            outside.mkdir()
            (outside / "old.7.html").write_text("outside old")
            (outside / "my-notes.7.html").write_text("outside notes")
            with generate.TransactionalDirectory.begin(
                output, root, generate.MAN7_MANIFEST, generate.read_owned_files
            ) as transaction:
                transaction.output.write_atomic("index.html", "old index")
                generate.write_man_manifest(
                    transaction.output,
                    {"index.html", "pl/old.7.html", "pl/my-notes.7.html"},
                )
                transaction.commit()
            (output / "pl").symlink_to(outside)

            with generate.TransactionalDirectory.begin(
                output, root, generate.MAN7_MANIFEST, generate.read_owned_files
            ) as transaction:
                transaction.output.write_atomic("index.html", "new index")
                generate.write_man_manifest(transaction.output, {"index.html"})
                transaction.commit()

            self.assertTrue((output / "pl").is_symlink())
            self.assertEqual((outside / "old.7.html").read_text(), "outside old")
            self.assertEqual((outside / "my-notes.7.html").read_text(), "outside notes")

    def test_man_manifest_ignores_missing_malformed_and_unsafe_entries(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "man7"
            outside = root / "outside"
            output.mkdir()
            outside.mkdir()
            sentinel = outside / "sentinel.json"
            sentinel.write_text("sentinel")

            with generate.OutputDirectory.open(output, root) as directory:
                self.assertEqual(generate.read_owned_files(directory), set())
                directory.write_atomic(generate.MAN7_MANIFEST, "{")
                self.assertEqual(generate.read_owned_files(directory), set())
                directory.write_atomic(
                    generate.MAN7_MANIFEST,
                    json.dumps(
                        {
                            "files": [
                                None,
                                5,
                                "../outside/escape.html",
                                "/absolute.html",
                                "..",
                                "safe.2.html",
                            ]
                        }
                    ),
                )
                self.assertEqual(generate.read_owned_files(directory), {"safe.2.html"})

                (output / generate.MAN7_MANIFEST).unlink()
                (output / generate.MAN7_MANIFEST).symlink_to(sentinel)
                with self.assertRaises(ValueError):
                    generate.read_owned_files(directory)
                generate.write_man_manifest(directory, {"safe.2.html"})

            self.assertEqual(sentinel.read_text(), "sentinel")
            self.assertFalse((output / generate.MAN7_MANIFEST).is_symlink())
            self.assertEqual(
                json.loads((output / generate.MAN7_MANIFEST).read_text()),
                {"files": ["safe.2.html"]},
            )

    def test_transaction_rejects_active_directory_swap(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "man7"
            outside = root / "outside"
            outside.mkdir()
            with generate.TransactionalDirectory.begin(
                output, root, generate.MAN7_MANIFEST, generate.read_owned_files
            ) as transaction:
                transaction.output.write_atomic("index.html", "old index")
                generate.write_man_manifest(transaction.output, {"index.html"})
                transaction.commit()
            before = (output / "index.html").read_text()

            with self.assertRaises(RuntimeError):
                with generate.TransactionalDirectory.begin(
                    output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                ) as transaction:
                    transaction.output.write_atomic("index.html", "new index")
                    generate.write_man_manifest(transaction.output, {"index.html"})
                    backup = root / "man7-original"
                    output.rename(backup)
                    output.symlink_to(outside)
                    transaction.commit()

            self.assertEqual((root / "man7-original" / "index.html").read_text(), before)
            self.assertTrue(output.is_symlink())
            self.assertFalse((outside / "index.html").exists())
            self.assertEqual(
                [path for path in root.iterdir() if path.name.startswith(".astia-stage-")],
                [],
            )

    def test_manifest_reader_rejects_non_regular_entries_without_blocking(self):
        def timeout(_signum, _frame):
            raise TimeoutError("manifest read blocked")

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "man7"
            outside = root / "outside"
            output.mkdir()
            outside.mkdir()
            sentinel = outside / "sentinel.json"
            sentinel.write_text("sentinel")

            with generate.OutputDirectory.open(output, root) as directory:
                self.assertIsNone(directory.read_manifest("manifest.json"))
                manifest = output / "manifest.json"
                manifest.symlink_to(sentinel)
                with self.assertRaises(ValueError):
                    directory.read_manifest("manifest.json")

                manifest.unlink()
                manifest.mkdir()
                with self.assertRaises(ValueError):
                    directory.read_manifest("manifest.json")
                manifest.rmdir()

                os.mkfifo(manifest)
                previous_handler = signal.signal(signal.SIGALRM, timeout)
                signal.setitimer(signal.ITIMER_REAL, 1)
                try:
                    with self.assertRaises(ValueError):
                        directory.read_manifest("manifest.json")
                finally:
                    signal.setitimer(signal.ITIMER_REAL, 0)
                    signal.signal(signal.SIGALRM, previous_handler)
                manifest.unlink()

                device = os.open("/dev/null", os.O_RDONLY)
                with patch.object(generate.os, "open", return_value=device):
                    with self.assertRaises(ValueError):
                        directory.read_manifest("manifest.json")

            self.assertEqual(sentinel.read_text(), "sentinel")

    def _old_man_generation(self, root: Path) -> Path:
        output = root / "man7"
        with generate.TransactionalDirectory.begin(
            output, root, generate.MAN7_MANIFEST, generate.read_owned_files
        ) as transaction:
            transaction.output.write_atomic("index.html", "old index")
            generate.write_man_manifest(transaction.output, {"index.html"})
            transaction.commit()
        return output

    def test_transaction_aborts_if_initial_snapshot_vanishes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            (output / "custom.2.html").write_text("custom")
            before = {
                path.name: path.read_bytes()
                for path in output.iterdir()
                if path.is_file()
            }

            with patch.object(
                generate,
                "directory_snapshot",
                side_effect=FileNotFoundError("snapshot race"),
            ):
                with self.assertRaises(RuntimeError):
                    generate.TransactionalDirectory.begin(
                        output,
                        root,
                        generate.MAN7_MANIFEST,
                        generate.read_owned_files,
                    )

            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in output.iterdir()
                    if path.is_file()
                },
                before,
            )
            self.assertEqual(
                [path for path in root.iterdir() if path.name.startswith(".astia-stage-")],
                [],
            )

    def test_transaction_aborts_if_commit_snapshot_vanishes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            (output / "custom.2.html").write_text("custom")
            before = {
                path.name: path.read_bytes()
                for path in output.iterdir()
                if path.is_file()
            }
            original_snapshot = generate.directory_snapshot
            calls = 0

            def flaky_snapshot(directory, prefix=""):
                nonlocal calls
                calls += 1
                if calls == 2:
                    raise FileNotFoundError("snapshot race")
                return original_snapshot(directory, prefix)

            with patch.object(
                generate, "directory_snapshot", side_effect=flaky_snapshot
            ):
                with self.assertRaises(RuntimeError):
                    with generate.TransactionalDirectory.begin(
                        output,
                        root,
                        generate.MAN7_MANIFEST,
                        generate.read_owned_files,
                    ) as transaction:
                        transaction.output.write_atomic("index.html", "new index")
                        generate.write_man_manifest(
                            transaction.output, {"index.html"}
                        )
                        transaction.commit()

            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in output.iterdir()
                    if path.is_file()
                },
                before,
            )
            self.assertEqual(
                [path for path in root.iterdir() if path.name.startswith(".astia-stage-")],
                [],
            )

    def test_copy_closes_source_descriptors_when_destination_open_fails(self):
        fd_root = Path("/proc/self/fd")
        if not fd_root.is_dir():
            self.skipTest("procfs is unavailable")
        cases = ("directory", "file")
        for kind in cases:
            with self.subTest(kind=kind):
                with tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    source = root / "source"
                    destination = root / "destination"
                    source.mkdir()
                    destination.mkdir()
                    if kind == "directory":
                        (source / "sub").mkdir()
                        (source / "sub" / "payload").write_text("payload")
                    else:
                        (source / "payload.bin").write_text("payload")
                    source_fd = os.open(
                        source, os.O_RDONLY | os.O_DIRECTORY
                    )
                    destination_fd = os.open(
                        destination, os.O_RDONLY | os.O_DIRECTORY
                    )
                    before = len(list(fd_root.iterdir()))
                    real_open = generate.os.open

                    def fail_open(path, flags, mode=0o777, *, dir_fd=None):
                        target = "sub" if kind == "directory" else "payload.bin"
                        if (
                            path == target
                            and dir_fd == destination_fd
                            and (
                                flags & os.O_DIRECTORY
                                if kind == "directory"
                                else flags & os.O_WRONLY
                            )
                        ):
                            raise OSError("destination open failure")
                        return real_open(path, flags, mode, dir_fd=dir_fd)

                    try:
                        with patch.object(
                            generate.os, "open", side_effect=fail_open
                        ), patch.object(
                            generate.os, "link", side_effect=OSError("no link")
                        ):
                            with self.assertRaises(OSError):
                                generate.copy_unowned_entries(
                                    source_fd,
                                    destination_fd,
                                    set(),
                                    "manifest.json",
                                )
                        self.assertEqual(len(list(fd_root.iterdir())), before)
                    finally:
                        os.close(source_fd)
                        os.close(destination_fd)

    def test_transaction_rejects_special_manifest_entries(self):
        cases = ("symlink", "directory", "fifo", "socket")
        for kind in cases:
            with self.subTest(kind=kind):
                with tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    output = self._old_man_generation(root)
                    outside = root / "outside"
                    outside.mkdir()
                    sentinel = outside / "sentinel.json"
                    sentinel.write_text("sentinel")
                    manifest = output / generate.MAN7_MANIFEST
                    manifest.unlink()
                    connection = None
                    if kind == "symlink":
                        manifest.symlink_to(sentinel)
                    elif kind == "directory":
                        manifest.mkdir()
                    elif kind == "fifo":
                        os.mkfifo(manifest)
                    else:
                        connection = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                        connection.bind(str(manifest))
                    try:
                        with self.assertRaises(ValueError):
                            generate.TransactionalDirectory.begin(
                                output,
                                root,
                                generate.MAN7_MANIFEST,
                                generate.read_owned_files,
                            )
                        self.assertEqual((output / "index.html").read_text(), "old index")
                        self.assertEqual(sentinel.read_text(), "sentinel")
                        self.assertTrue((output / generate.MAN7_MANIFEST).exists())
                        self.assertEqual(
                            [path for path in root.iterdir() if path.name.startswith(".astia-stage-")],
                            [],
                        )
                    finally:
                        if connection is not None:
                            connection.close()

    def test_transaction_rejects_unpreservable_unowned_entries(self):
        cases = ("socket", "device")
        for kind in cases:
            with self.subTest(kind=kind):
                with tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    output = self._old_man_generation(root)
                    connection = None
                    if kind == "socket":
                        connection = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                        connection.bind(str(output / "entry"))
                        context = None
                    else:
                        (output / "entry").write_text("device placeholder")
                        original_stat = generate.os.stat

                        def fake_stat(path, *, dir_fd=None, follow_symlinks=True):
                            if path == "entry":
                                return os.stat_result(
                                    (stat.S_IFCHR | 0o600, 0, 0, 0, 0, 0, 0, 0, 0, 0)
                                )
                            return original_stat(
                                path, dir_fd=dir_fd, follow_symlinks=follow_symlinks
                            )

                        context = patch.object(generate.os, "stat", side_effect=fake_stat)
                    try:
                        if context is not None:
                            with context, patch.object(
                                generate.os, "link", side_effect=OSError("no device link")
                            ):
                                with self.assertRaises(ValueError):
                                    generate.TransactionalDirectory.begin(
                                        output,
                                        root,
                                        generate.MAN7_MANIFEST,
                                        generate.read_owned_files,
                                    )
                        else:
                            with self.assertRaises(ValueError):
                                generate.TransactionalDirectory.begin(
                                    output,
                                    root,
                                    generate.MAN7_MANIFEST,
                                    generate.read_owned_files,
                                )
                        self.assertEqual((output / "index.html").read_text(), "old index")
                        self.assertTrue((output / "entry").exists())
                        self.assertEqual(
                            [path for path in root.iterdir() if path.name.startswith(".astia-stage-")],
                            [],
                        )
                    finally:
                        if connection is not None:
                            connection.close()

    def test_transaction_preserves_directory_metadata(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            private = output / "private"
            private.mkdir()
            previous_umask = os.umask(0o022)
            try:
                os.chmod(output, 0o700)
                os.chmod(private, 0o750)
                output_info = output.stat()
                private_info = private.stat()
                with generate.TransactionalDirectory.begin(
                    output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                ) as transaction:
                    transaction.output.write_atomic("index.html", "new index")
                    generate.write_man_manifest(transaction.output, {"index.html"})
                    transaction.commit()
                result_info = output.stat()
                result_private = (output / "private").stat()
                self.assertEqual(stat.S_IMODE(result_info.st_mode), 0o700)
                self.assertEqual(stat.S_IMODE(result_private.st_mode), 0o750)
                self.assertEqual(
                    (result_info.st_uid, result_info.st_gid),
                    (output_info.st_uid, output_info.st_gid),
                )
                self.assertEqual(
                    (result_private.st_uid, result_private.st_gid),
                    (private_info.st_uid, private_info.st_gid),
                )
            finally:
                os.umask(previous_umask)

    def test_copy_fallback_handles_short_writes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            payload = bytes(range(256)) * 4
            payload_path = output / "payload.bin"
            payload_path.write_bytes(payload)
            os.chmod(payload_path, 0o640)
            payload_info = payload_path.stat()
            writes = []
            original_write = generate.os.write

            def short_write(descriptor, data):
                writes.append(len(data))
                return original_write(descriptor, data[:3])

            with patch.object(generate.os, "link", side_effect=OSError("no link")):
                with patch.object(generate.os, "write", side_effect=short_write):
                    with generate.TransactionalDirectory.begin(
                        output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                    ) as transaction:
                        transaction.output.write_atomic("index.html", "new index")
                        generate.write_man_manifest(transaction.output, {"index.html"})
                        transaction.commit()

            self.assertGreater(len(writes), 1)
            copied = output / "payload.bin"
            self.assertEqual(copied.read_bytes(), payload)
            copied_info = copied.stat()
            self.assertEqual(stat.S_IMODE(copied_info.st_mode), 0o640)
            self.assertEqual(
                (copied_info.st_uid, copied_info.st_gid),
                (payload_info.st_uid, payload_info.st_gid),
            )
            self.assertEqual((output / "index.html").read_text(), "new index")

    def test_transaction_aborts_when_active_content_changes(self):
        cases = ("added", "replaced")
        for kind in cases:
            with self.subTest(kind=kind):
                with tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    output = self._old_man_generation(root)
                    with self.assertRaises(RuntimeError):
                        with generate.TransactionalDirectory.begin(
                            output,
                            root,
                            generate.MAN7_MANIFEST,
                            generate.read_owned_files,
                        ) as transaction:
                            transaction.output.write_atomic("index.html", "new index")
                            generate.write_man_manifest(transaction.output, {"index.html"})
                            if kind == "added":
                                (output / "late.txt").write_text("late")
                            else:
                                (output / "index.html").write_text("externally changed")
                            transaction.commit()
                    if kind == "added":
                        self.assertEqual((output / "late.txt").read_text(), "late")
                        self.assertEqual((output / "index.html").read_text(), "old index")
                    else:
                        self.assertEqual(
                            (output / "index.html").read_text(), "externally changed"
                        )
                    self.assertEqual(
                        [path for path in root.iterdir() if path.name.startswith(".astia-stage-")],
                        [],
                    )

    def test_transaction_reports_post_activation_cleanup_failure(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            with warnings.catch_warnings(record=True) as caught:
                warnings.simplefilter("always")
                with patch.object(
                    generate,
                    "clear_directory",
                    side_effect=OSError("deferred cleanup"),
                ):
                    with generate.TransactionalDirectory.begin(
                        output,
                        root,
                        generate.MAN7_MANIFEST,
                        generate.read_owned_files,
                    ) as transaction:
                        transaction.output.write_atomic("index.html", "new index")
                        generate.write_man_manifest(
                            transaction.output, {"index.html"}
                        )
                        transaction.commit()
            self.assertEqual((output / "index.html").read_text(), "new index")
            retained = [
                path
                for path in root.iterdir()
                if path.name.startswith(".astia-clean-")
                or path.name.startswith(".astia-stage-")
            ]
            self.assertEqual(len(retained), 1)
            messages = [str(item.message) for item in caught]
            self.assertTrue(
                any(
                    "deferred cleanup" in message
                    and retained[0].name in message
                    and "deferred cleanup" in message
                    for message in messages
                )
            )
            shutil.rmtree(retained[0])

    def test_transaction_closes_directory_descriptors(self):
        fd_root = Path("/proc/self/fd")
        if not fd_root.is_dir():
            self.skipTest("procfs is unavailable")
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            before = len(list(fd_root.iterdir()))
            for _ in range(3):
                with generate.TransactionalDirectory.begin(
                    output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                ) as transaction:
                    transaction.output.write_atomic("index.html", "new index")
                    generate.write_man_manifest(transaction.output, {"index.html"})
                    transaction.commit()
            manifest = output / generate.MAN7_MANIFEST
            manifest.unlink()
            manifest.symlink_to(root / "outside-fd")
            with self.assertRaises(ValueError):
                generate.TransactionalDirectory.begin(
                    output,
                    root,
                    generate.MAN7_MANIFEST,
                    generate.read_owned_files,
                )
            after = len(list(fd_root.iterdir()))
            self.assertEqual(after, before)

    def test_transaction_aborts_on_entry_injected_before_activation(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            before = {
                path.name: path.read_bytes()
                for path in output.iterdir()
                if path.is_file()
            }

            def inject_entry():
                (output / "late.txt").write_text("late")

            with self.assertRaises(RuntimeError):
                with generate.TransactionalDirectory.begin(
                    output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                ) as transaction:
                    transaction.output.write_atomic("index.html", "new index")
                    generate.write_man_manifest(transaction.output, {"index.html"})
                    transaction.commit(before_activation=inject_entry)

            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in output.iterdir()
                    if path.is_file() and path.name != "late.txt"
                },
                before,
            )
            self.assertEqual((output / "late.txt").read_text(), "late")
            self.assertEqual(
                [
                    path
                    for path in root.iterdir()
                    if path.name.startswith(".astia-stage-")
                    or path.name.startswith(".astia-retired-")
                ],
                [],
            )

    def test_copy_preserves_xattrs_for_fallback_and_directories(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            payload = output / "payload.bin"
            payload.write_bytes(b"payload")
            os.setxattr(payload, "user.astia", b"file-xattr")
            private = output / "private"
            private.mkdir()
            os.setxattr(private, "user.astia", b"dir-xattr")
            os.setxattr(output, "user.astia", b"root-xattr")
            with patch.object(generate.os, "link", side_effect=OSError("no link")):
                with generate.TransactionalDirectory.begin(
                    output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                ) as transaction:
                    transaction.output.write_atomic("index.html", "new index")
                    generate.write_man_manifest(transaction.output, {"index.html"})
                    transaction.commit()

            self.assertEqual(
                os.getxattr(output / "payload.bin", "user.astia"), b"file-xattr"
            )
            self.assertEqual(
                os.getxattr(output / "private", "user.astia"), b"dir-xattr"
            )
            self.assertEqual(os.getxattr(output, "user.astia"), b"root-xattr")
    def test_transaction_aborts_when_active_hash_read_fails(self):
        for error_number in (errno.EACCES, errno.EIO):
            with self.subTest(error_number=error_number):
                with tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    output = self._old_man_generation(root)
                    before = {
                        path.name: path.read_bytes()
                        for path in output.iterdir()
                        if path.is_file()
                    }
                    real_open = generate.os.open

                    def fail_hash_open(path, flags, mode=0o777, *, dir_fd=None):
                        if path == "index.html" and (flags & os.O_ACCMODE) == os.O_RDONLY:
                            raise OSError(
                                error_number, os.strerror(error_number)
                            )
                        return real_open(path, flags, mode, dir_fd=dir_fd)

                    with patch.object(
                        generate.os, "open", side_effect=fail_hash_open
                    ):
                        with self.assertRaises(RuntimeError):
                            generate.TransactionalDirectory.begin(
                                output,
                                root,
                                generate.MAN7_MANIFEST,
                                generate.read_owned_files,
                            )

                    self.assertEqual(
                        {
                            path.name: path.read_bytes()
                            for path in output.iterdir()
                            if path.is_file()
                        },
                        before,
                    )
                    self.assertEqual(
                        [
                            path
                            for path in root.iterdir()
                            if path.name.startswith(".astia-stage-")
                            or path.name.startswith(".astia-retired-")
                        ],
                        [],
                    )

    def test_content_digest_alone_aborts_in_place_edit(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            page = output / "index.html"
            original_stat = page.stat()
            original_manifest = (output / generate.MAN7_MANIFEST).read_bytes()
            real_metadata = generate._entry_metadata

            def coarsened_metadata(descriptor, name):
                metadata = real_metadata(descriptor, name)
                return metadata[:7] + (0,) + metadata[8:]

            def edit_in_place():
                current = page.read_bytes()
                replacement = b"N" + current[1:]
                self.assertEqual(len(current), len(replacement))
                with page.open("r+b") as handle:
                    handle.write(replacement)
                os.utime(
                    page,
                    ns=(original_stat.st_atime_ns, original_stat.st_mtime_ns),
                )

            with patch.object(
                generate, "_entry_metadata", side_effect=coarsened_metadata
            ):
                with self.assertRaises(RuntimeError):
                    with generate.TransactionalDirectory.begin(
                        output,
                        root,
                        generate.MAN7_MANIFEST,
                        generate.read_owned_files,
                    ) as transaction:
                        transaction.output.write_atomic("index.html", "new index")
                        generate.write_man_manifest(
                            transaction.output, {"index.html"}
                        )
                        transaction.commit(before_activation=edit_in_place)

            self.assertTrue(page.read_bytes().startswith(b"N"))
            self.assertEqual(
                (output / generate.MAN7_MANIFEST).read_bytes(), original_manifest
            )
            self.assertEqual(
                [
                    path
                    for path in root.iterdir()
                    if path.name.startswith(".astia-stage-")
                    or path.name.startswith(".astia-retired-")
                ],
                [],
            )

    def test_copy_aborts_if_regular_file_becomes_fifo_at_open(self):
        def timeout(_signum, _frame):
            raise TimeoutError("copy open blocked")

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            payload = output / "payload.bin"
            payload.write_bytes(b"payload")
            original_index = (output / "index.html").read_bytes()
            original_manifest = (output / generate.MAN7_MANIFEST).read_bytes()
            real_open = generate.os.open
            calls = 0

            def replace_at_open(path, flags, mode=0o777, *, dir_fd=None):
                nonlocal calls
                if path == "payload.bin":
                    calls += 1
                    if calls == 2:
                        payload.unlink()
                        os.mkfifo(payload)
                return real_open(path, flags, mode, dir_fd=dir_fd)

            previous_handler = signal.signal(signal.SIGALRM, timeout)
            signal.setitimer(signal.ITIMER_REAL, 2)
            try:
                with patch.object(
                    generate.os, "open", side_effect=replace_at_open
                ):
                    with self.assertRaises(ValueError):
                        generate.TransactionalDirectory.begin(
                            output,
                            root,
                            generate.MAN7_MANIFEST,
                            generate.read_owned_files,
                        )
            finally:
                signal.setitimer(signal.ITIMER_REAL, 0)
                signal.signal(signal.SIGALRM, previous_handler)

            self.assertTrue(stat.S_ISFIFO(os.lstat(payload).st_mode))
            self.assertEqual((output / "index.html").read_bytes(), original_index)
            self.assertEqual(
                (output / generate.MAN7_MANIFEST).read_bytes(), original_manifest
            )
            self.assertEqual(
                [
                    path
                    for path in root.iterdir()
                    if path.name.startswith(".astia-stage-")
                    or path.name.startswith(".astia-retired-")
                ],
                [],
            )

    def test_transaction_aborts_if_owned_page_is_edited_in_place(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            page = output / "index.html"
            original_stat = page.stat()
            original_manifest = (output / generate.MAN7_MANIFEST).read_bytes()

            def edit_in_place():
                current = page.read_bytes()
                replacement = b"N" + current[1:]
                self.assertEqual(len(current), len(replacement))
                with page.open("r+b") as handle:
                    handle.write(replacement)
                os.utime(
                    page,
                    ns=(original_stat.st_atime_ns, original_stat.st_mtime_ns),
                )

            with self.assertRaises(RuntimeError):
                with generate.TransactionalDirectory.begin(
                    output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                ) as transaction:
                    transaction.output.write_atomic("index.html", "new index")
                    generate.write_man_manifest(transaction.output, {"index.html"})
                    transaction.commit(before_activation=edit_in_place)

            self.assertTrue(page.read_bytes().startswith(b"N"))
            self.assertEqual(
                (output / generate.MAN7_MANIFEST).read_bytes(), original_manifest
            )
            self.assertEqual(
                [
                    path
                    for path in root.iterdir()
                    if path.name.startswith(".astia-stage-")
                    or path.name.startswith(".astia-retired-")
                ],
                [],
            )

    def test_post_exchange_snapshot_error_does_not_fail_activation(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            real_snapshot = generate.directory_snapshot
            calls = 0
            stderr = io.StringIO()

            def fail_retirement_snapshot(directory, prefix=""):
                nonlocal calls
                calls += 1
                if calls == 4:
                    raise RuntimeError("snapshot-read-EIO")
                return real_snapshot(directory, prefix)

            with warnings.catch_warnings():
                warnings.simplefilter("error")
                with redirect_stderr(stderr):
                    with patch.object(
                        generate,
                        "directory_snapshot",
                        side_effect=fail_retirement_snapshot,
                    ):
                        with generate.TransactionalDirectory.begin(
                            output,
                            root,
                            generate.MAN7_MANIFEST,
                            generate.read_owned_files,
                        ) as transaction:
                            transaction.output.write_atomic("index.html", "new index")
                            generate.write_man_manifest(
                                transaction.output, {"index.html"}
                            )
                            transaction.commit()

            self.assertEqual((output / "index.html").read_text(), "new index")
            retired = [
                path
                for path in root.iterdir()
                if path.name.startswith(".astia-retired-")
            ]
            self.assertEqual(len(retired), 1)
            self.assertEqual((retired[0] / "index.html").read_text(), "old index")
            diagnostic = stderr.getvalue()
            self.assertIn("deferred cleanup", diagnostic)
            self.assertIn(str(retired[0].resolve()), diagnostic)
            self.assertIn("snapshot-read-EIO", diagnostic)
            shutil.rmtree(retired[0])

    def test_stage_replacement_before_identity_check_is_preserved(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            fixed = b"\x02" * 8
            candidate_name = f".astia-stage-{fixed.hex()}"
            backup_name = "original-stage"
            real_urandom = generate.os.urandom
            real_stat = generate.os.stat
            replaced = False
            before = {
                path.name: path.read_bytes()
                for path in output.iterdir()
                if path.is_file()
            }

            def urandom(size):
                return fixed if size == 8 else real_urandom(size)

            def replace_on_stat(path, *, dir_fd=None, follow_symlinks=True):
                nonlocal replaced
                if (
                    not replaced
                    and path == candidate_name
                    and dir_fd is not None
                ):
                    replaced = True
                    os.rename(
                        candidate_name,
                        backup_name,
                        src_dir_fd=dir_fd,
                        dst_dir_fd=dir_fd,
                    )
                    os.mkdir(candidate_name, 0o700, dir_fd=dir_fd)
                    replacement_dir = os.open(
                        candidate_name,
                        os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW,
                        dir_fd=dir_fd,
                    )
                    try:
                        descriptor = os.open(
                            "replacement",
                            os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
                            0o600,
                            dir_fd=replacement_dir,
                        )
                        try:
                            os.write(descriptor, b"replacement")
                        finally:
                            os.close(descriptor)
                    finally:
                        os.close(replacement_dir)
                return real_stat(
                    path, dir_fd=dir_fd, follow_symlinks=follow_symlinks
                )

            with patch.object(generate.os, "urandom", side_effect=urandom), patch.object(
                generate.os, "stat", side_effect=replace_on_stat
            ):
                with self.assertRaises(RuntimeError):
                    generate.TransactionalDirectory.begin(
                        output,
                        root,
                        generate.MAN7_MANIFEST,
                        generate.read_owned_files,
                    )

            replacement = root / candidate_name
            backup = root / backup_name
            self.assertTrue(replacement.is_dir())
            self.assertEqual((replacement / "replacement").read_bytes(), b"replacement")
            self.assertTrue(backup.is_dir())
            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in output.iterdir()
                    if path.is_file()
                },
                before,
            )

    def test_cleanup_replacement_between_identity_check_and_removal_is_preserved(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            stage = root / ".astia-stage-cleanup"
            stage.mkdir()
            (stage / "old.bin").write_bytes(b"old")
            backup = root / "original-stage"
            parent = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
            stage_fd = os.open(stage, os.O_RDONLY | os.O_DIRECTORY)
            expected = os.fstat(stage_fd)
            real_rename = generate.rename_noreplace
            replaced = False

            def replace_then_rename(parent_fd, first, second):
                nonlocal replaced
                if not replaced and first == stage.name:
                    replaced = True
                    os.rename(
                        first,
                        backup.name,
                        src_dir_fd=parent_fd,
                        dst_dir_fd=parent_fd,
                    )
                    os.mkdir(first, 0o700, dir_fd=parent_fd)
                    replacement_dir = os.open(
                        first,
                        os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW,
                        dir_fd=parent_fd,
                    )
                    try:
                        descriptor = os.open(
                            "replacement",
                            os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
                            0o600,
                            dir_fd=replacement_dir,
                        )
                        try:
                            os.write(descriptor, b"replacement")
                        finally:
                            os.close(descriptor)
                    finally:
                        os.close(replacement_dir)
                return real_rename(parent_fd, first, second)

            try:
                with patch.object(
                    generate, "rename_noreplace", side_effect=replace_then_rename
                ):
                    removed, retained, error = generate.quarantine_and_remove(
                        parent,
                        stage.name,
                        expected,
                        stage_fd,
                        ".astia-clean-",
                    )
            finally:
                os.close(stage_fd)
                os.close(parent)

            self.assertFalse(removed)
            self.assertIsNotNone(error)
            retained_path = root / retained
            self.assertEqual((retained_path / "replacement").read_bytes(), b"replacement")
            self.assertEqual((backup / "old.bin").read_bytes(), b"old")
            self.assertFalse((retained_path / "old.bin").exists())

    def test_symlink_collision_diagnostics_are_lexical(self):
        for kind in ("loop", "target"):
            with self.subTest(kind=kind):
                with tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    output = self._old_man_generation(root)
                    fixed = b"\x03" * 8
                    candidate_name = f".astia-stage-{fixed.hex()}"
                    candidate = root / candidate_name
                    target = root / "outside-target"
                    if kind == "loop":
                        candidate.symlink_to(candidate_name)
                    else:
                        target.mkdir()
                        candidate.symlink_to(target)
                    real_urandom = generate.os.urandom
                    calls = 0

                    def urandom(size):
                        nonlocal calls
                        calls += 1
                        if calls == 1:
                            return fixed
                        raise OSError("urandom-ENOSPC")

                    stderr = io.StringIO()
                    with warnings.catch_warnings():
                        warnings.simplefilter("error")
                        with redirect_stderr(stderr):
                            with patch.object(
                                generate.os, "urandom", side_effect=urandom
                            ):
                                with self.assertRaises(OSError):
                                    generate.TransactionalDirectory.begin(
                                        output,
                                        root,
                                        generate.MAN7_MANIFEST,
                                        generate.read_owned_files,
                                    )

                    diagnostic = stderr.getvalue()
                    self.assertIn(str(candidate), diagnostic)
                    self.assertIn("urandom-ENOSPC", diagnostic)
                    if kind == "target":
                        self.assertNotIn(str(target), diagnostic)
                    self.assertEqual(os.readlink(candidate), candidate_name if kind == "loop" else str(target))

    def test_staging_collision_is_never_deleted_after_urandom_failure(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            collision_name = ".astia-stage-0101010101010101"
            collision = root / collision_name
            collision.mkdir()
            (collision / "unrelated.bin").write_bytes(b"unrelated")
            before = {
                path.name: path.read_bytes()
                for path in output.iterdir()
                if path.is_file()
            }
            calls = 0

            def urandom(size):
                nonlocal calls
                calls += 1
                if calls == 1:
                    return b"\x01" * size
                raise OSError("urandom-ENOSPC")

            stderr = io.StringIO()
            with warnings.catch_warnings():
                warnings.simplefilter("error")
                with redirect_stderr(stderr):
                    with patch.object(generate.os, "urandom", side_effect=urandom):
                        with self.assertRaises(OSError):
                            generate.TransactionalDirectory.begin(
                                output,
                                root,
                                generate.MAN7_MANIFEST,
                                generate.read_owned_files,
                            )

            self.assertEqual(calls, 2)
            diagnostic = stderr.getvalue()
            self.assertIn(str(collision.resolve()), diagnostic)
            self.assertIn("preserved pre-existing", diagnostic)
            self.assertIn("urandom-ENOSPC", diagnostic)
            self.assertTrue(collision.is_dir())
            self.assertEqual((collision / "unrelated.bin").read_bytes(), b"unrelated")
            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in output.iterdir()
                    if path.is_file()
                },
                before,
            )
            stages = {
                path.name
                for path in root.iterdir()
                if path.name.startswith(".astia-stage-")
            }
            self.assertEqual(stages, {collision_name})
            self.assertEqual(
                [
                    path
                    for path in root.iterdir()
                    if path.name.startswith(".astia-retired-")
                ],
                [],
            )

    def test_post_exchange_urandom_failure_reports_staging_path(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            real_snapshot = generate.directory_snapshot
            real_urandom = generate.os.urandom
            calls = 0
            failing = False
            stderr = io.StringIO()

            def fail_retirement_snapshot(directory, prefix=""):
                nonlocal calls
                calls += 1
                if calls == 4:
                    raise RuntimeError("snapshot-read-EIO")
                return real_snapshot(directory, prefix)

            def fail_urandom(size):
                if failing:
                    raise OSError("urandom-ENOSPC")
                return real_urandom(size)

            def start_failing():
                nonlocal failing
                failing = True

            with warnings.catch_warnings():
                warnings.simplefilter("error")
                with redirect_stderr(stderr):
                    with patch.object(
                        generate,
                        "directory_snapshot",
                        side_effect=fail_retirement_snapshot,
                    ), patch.object(
                        generate.os, "urandom", side_effect=fail_urandom
                    ):
                        with generate.TransactionalDirectory.begin(
                            output,
                            root,
                            generate.MAN7_MANIFEST,
                            generate.read_owned_files,
                        ) as transaction:
                            transaction.output.write_atomic("index.html", "new index")
                            generate.write_man_manifest(
                                transaction.output, {"index.html"}
                            )
                            transaction.commit(before_activation=start_failing)

            self.assertEqual((output / "index.html").read_text(), "new index")
            staged = [
                path for path in root.iterdir() if path.name.startswith(".astia-stage-")
            ]
            retired = [
                path for path in root.iterdir() if path.name.startswith(".astia-retired-")
            ]
            self.assertEqual(len(staged), 1)
            self.assertEqual(retired, [])
            self.assertEqual((staged[0] / "index.html").read_text(), "old index")
            diagnostic = stderr.getvalue()
            self.assertIn(str(staged[0].resolve()), diagnostic)
            self.assertIn("snapshot-read-EIO", diagnostic)
            self.assertIn("urandom-ENOSPC", diagnostic)
            shutil.rmtree(staged[0])

    def test_urandom_failure_alone_reports_staging_path(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            real_urandom = generate.os.urandom
            failing = False
            stderr = io.StringIO()

            def fail_urandom(size):
                if failing:
                    raise OSError("urandom-ENOSPC")
                return real_urandom(size)

            def start_failing():
                nonlocal failing
                failing = True

            with warnings.catch_warnings():
                warnings.simplefilter("error")
                with redirect_stderr(stderr):
                    with patch.object(
                        generate,
                        "retirement_snapshots_match",
                        return_value=False,
                    ), patch.object(
                        generate.os, "urandom", side_effect=fail_urandom
                    ):
                        with generate.TransactionalDirectory.begin(
                            output,
                            root,
                            generate.MAN7_MANIFEST,
                            generate.read_owned_files,
                        ) as transaction:
                            transaction.output.write_atomic("index.html", "new index")
                            generate.write_man_manifest(
                                transaction.output, {"index.html"}
                            )
                            transaction.commit(before_activation=start_failing)

            self.assertEqual((output / "index.html").read_text(), "new index")
            staged = [
                path for path in root.iterdir() if path.name.startswith(".astia-stage-")
            ]
            retired = [
                path for path in root.iterdir() if path.name.startswith(".astia-retired-")
            ]
            self.assertEqual(len(staged), 1)
            self.assertEqual(retired, [])
            self.assertEqual((staged[0] / "index.html").read_text(), "old index")
            diagnostic = stderr.getvalue()
            self.assertIn(str(staged[0].resolve()), diagnostic)
            self.assertIn("urandom-ENOSPC", diagnostic)
            shutil.rmtree(staged[0])

    def test_transaction_succeeds_when_warnings_are_errors(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            stderr = io.StringIO()
            with warnings.catch_warnings():
                warnings.simplefilter("error")
                with redirect_stderr(stderr):
                    with patch.object(
                        generate,
                        "clear_directory",
                        side_effect=OSError("deferred cleanup"),
                    ):
                        with generate.TransactionalDirectory.begin(
                            output,
                            root,
                            generate.MAN7_MANIFEST,
                            generate.read_owned_files,
                        ) as transaction:
                            transaction.output.write_atomic("index.html", "new index")
                            generate.write_man_manifest(
                                transaction.output, {"index.html"}
                            )
                            transaction.commit()
            self.assertEqual((output / "index.html").read_text(), "new index")
            retained = [
                path
                for path in root.iterdir()
                if path.name.startswith(".astia-clean-")
                or path.name.startswith(".astia-stage-")
            ]
            self.assertEqual(len(retained), 1)
            diagnostic = stderr.getvalue()
            self.assertIn("deferred cleanup", diagnostic)
            self.assertIn(retained[0].name, diagnostic)
            self.assertIn("deferred cleanup", diagnostic)
            shutil.rmtree(retained[0])

    def test_transaction_aborts_if_xattr_changes_at_activation_boundary(self):
        for kind in ("directory", "root"):
            with self.subTest(kind=kind):
                with tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    output = self._old_man_generation(root)
                    watched = output / "watched"
                    watched.mkdir()
                    os.setxattr(watched, "user.astia", b"old")
                    os.setxattr(output, "user.astia", b"old")
                    before = {
                        path.name: path.read_bytes()
                        for path in output.iterdir()
                        if path.is_file()
                    }

                    def mutate():
                        target = watched if kind == "directory" else output
                        os.setxattr(target, "user.astia", b"new")

                    with self.assertRaises(RuntimeError):
                        with generate.TransactionalDirectory.begin(
                            output,
                            root,
                            generate.MAN7_MANIFEST,
                            generate.read_owned_files,
                        ) as transaction:
                            transaction.output.write_atomic("index.html", "new index")
                            generate.write_man_manifest(
                                transaction.output, {"index.html"}
                            )
                            transaction.commit(before_activation=mutate)

                    self.assertEqual(
                        {
                            path.name: path.read_bytes()
                            for path in output.iterdir()
                            if path.is_file()
                        },
                        before,
                    )
                    self.assertEqual(
                        os.getxattr(
                            watched if kind == "directory" else output,
                            "user.astia",
                        ),
                        b"new",
                    )
                    self.assertEqual(
                        [
                            path
                            for path in root.iterdir()
                            if path.name.startswith(".astia-stage-")
                            or path.name.startswith(".astia-retired-")
                        ],
                        [],
                    )

    def test_replace_xattrs_removes_destination_only_user_xattr(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "source"
            destination = root / "destination"
            source.mkdir()
            destination.mkdir()
            os.setxattr(destination, "user.inherited", b"inherited")
            source_fd = os.open(source, os.O_RDONLY | os.O_DIRECTORY)
            destination_fd = os.open(destination, os.O_RDONLY | os.O_DIRECTORY)
            try:
                generate.replace_xattrs(source_fd, destination_fd, None, ".")
            finally:
                os.close(source_fd)
                os.close(destination_fd)
            self.assertEqual(os.listxattr(destination), [])

    def test_copy_preserves_posix_acl(self):
        setfacl = shutil.which("setfacl")
        if setfacl is None:
            self.skipTest("setfacl is unavailable; ACL integration test skipped")
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            payload = output / "payload.bin"
            payload.write_bytes(b"payload")
            result = subprocess.run(
                [setfacl, "-m", "u:root:r", str(payload)],
                capture_output=True,
                text=True,
            )
            if result.returncode != 0:
                self.skipTest(
                    f"setfacl failed; ACL integration test skipped: {result.stderr.strip()}"
                )
            acl_value = os.getxattr(payload, "system.posix_acl_access")

            with patch.object(generate.os, "link", side_effect=OSError("no link")):
                with generate.TransactionalDirectory.begin(
                    output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                ) as transaction:
                    transaction.output.write_atomic("index.html", "new index")
                    generate.write_man_manifest(transaction.output, {"index.html"})
                    transaction.commit()

            self.assertEqual(
                os.getxattr(output / "payload.bin", "system.posix_acl_access"),
                acl_value,
            )

    def test_copy_removes_inherited_default_acl_when_absent_from_source(self):
        setfacl = shutil.which("setfacl")
        if setfacl is None:
            self.skipTest("setfacl is unavailable; default ACL test skipped")
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            plain = output / "plain"
            plain.mkdir()
            result = subprocess.run(
                [setfacl, "-d", "-m", "u:root:r", str(output)],
                capture_output=True,
                text=True,
            )
            if result.returncode != 0:
                self.skipTest(
                    f"setfacl failed; default ACL test skipped: {result.stderr.strip()}"
                )
            self.assertFalse(
                "system.posix_acl_default" in os.listxattr(plain),
                "fixture plain directory must predate the root default ACL",
            )

            with generate.TransactionalDirectory.begin(
                output, root, generate.MAN7_MANIFEST, generate.read_owned_files
            ) as transaction:
                transaction.output.write_atomic("index.html", "new index")
                generate.write_man_manifest(transaction.output, {"index.html"})
                transaction.commit()

            attributes = os.listxattr(output / "plain")
            self.assertNotIn("system.posix_acl_default", attributes)
            self.assertNotIn("system.posix_acl_access", attributes)

    def test_transaction_requires_proc_fd(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            before = {
                path.name: path.read_bytes()
                for path in output.iterdir()
                if path.is_file()
            }
            with patch.object(generate, "PROC_FD_ROOT", root / "missing-proc"):
                with self.assertRaises(ValueError):
                    generate.TransactionalDirectory.begin(
                        output,
                        root,
                        generate.MAN7_MANIFEST,
                        generate.read_owned_files,
                    )
            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in output.iterdir()
                    if path.is_file()
                },
                before,
            )

    def test_transaction_aborts_if_xattr_cannot_be_preserved(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            payload = output / "payload.bin"
            payload.write_bytes(b"payload")
            os.setxattr(payload, "user.astia", b"file-xattr")
            original = {
                path.name: path.read_bytes()
                for path in output.iterdir()
                if path.is_file()
            }
            real_setxattr = generate.os.setxattr

            def fail_setxattr(path, attribute, value, flags=0, *, follow_symlinks=True):
                if attribute == "user.astia":
                    raise OSError("injected xattr failure")
                return real_setxattr(
                    path,
                    attribute,
                    value,
                    flags=flags,
                    follow_symlinks=follow_symlinks,
                )

            with patch.object(generate.os, "link", side_effect=OSError("no link")):
                with patch.object(generate.os, "setxattr", side_effect=fail_setxattr):
                    with self.assertRaises(ValueError):
                        with generate.TransactionalDirectory.begin(
                            output,
                            root,
                            generate.MAN7_MANIFEST,
                            generate.read_owned_files,
                        ) as transaction:
                            transaction.output.write_atomic(
                                "index.html", "new index"
                            )
                            generate.write_man_manifest(
                                transaction.output, {"index.html"}
                            )
                            transaction.commit()

            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in output.iterdir()
                    if path.is_file()
                },
                original,
            )
            self.assertEqual(
                os.getxattr(output / "payload.bin", "user.astia"), b"file-xattr"
            )
            self.assertEqual(
                [
                    path
                    for path in root.iterdir()
                    if path.name.startswith(".astia-stage-")
                    or path.name.startswith(".astia-retired-")
                ],
                [],
            )

    def test_transaction_preserves_retired_tree_when_mutation_races_exchange(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = self._old_man_generation(root)
            (output / "old-unrelated").write_text("old unrelated")
            original_exchange = generate.exchange_directories

            def mutate_then_exchange(parent, first, second):
                (output / "late.txt").write_text("late")
                return original_exchange(parent, first, second)

            with warnings.catch_warnings(record=True) as caught:
                warnings.simplefilter("always")
                with patch.object(
                    generate,
                    "exchange_directories",
                    side_effect=mutate_then_exchange,
                ):
                    with generate.TransactionalDirectory.begin(
                        output, root, generate.MAN7_MANIFEST, generate.read_owned_files
                    ) as transaction:
                        transaction.output.write_atomic("index.html", "new index")
                        generate.write_man_manifest(
                            transaction.output, {"index.html"}
                        )
                        transaction.commit()

            self.assertEqual((output / "index.html").read_text(), "new index")
            self.assertFalse((output / "late.txt").exists())
            self.assertEqual((output / "old-unrelated").read_text(), "old unrelated")
            retired = [
                path
                for path in root.iterdir()
                if path.name.startswith(".astia-retired-")
                or path.name.startswith(".astia-stage-")
            ]
            self.assertEqual(len(retired), 1)
            self.assertEqual((retired[0] / "index.html").read_text(), "old index")
            self.assertEqual((retired[0] / "late.txt").read_text(), "late")
            self.assertEqual(
                (retired[0] / "old-unrelated").read_text(), "old unrelated"
            )
            self.assertTrue(
                any(
                    "retired generation retained" in str(item.message)
                    and retired[0].name in str(item.message)
                    for item in caught
                )
            )
            shutil.rmtree(retired[0])

    def test_export_cleanup_uses_manifest_ownership(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            export_dir = root / "section2"
            outside = root / "outside"
            export_dir.mkdir()
            outside.mkdir()
            sentinel = outside / "sentinel.md"
            sentinel.write_text("sentinel")
            (export_dir / "notes.md").write_text("notes")
            (export_dir / "syscall-9-custom.md").write_text("custom")
            (export_dir / "syscall-0-stale.md").write_text("stale")
            (export_dir / "syscall-0-stale-link.md").symlink_to(sentinel)
            (export_dir / "syscall-0-fake-0.md").symlink_to(sentinel)
            (export_dir / "manifest.json").write_text(
                json.dumps(
                    {
                        "section": 2,
                        "count": 4,
                        "pages": [
                            {"markdown": "syscall-0-stale.md"},
                            {"markdown": "syscall-0-stale-link.md"},
                            {"markdown": "notes.md"},
                            {"markdown": "../outside/escape.md"},
                        ],
                    }
                )
            )
            canonical, pages, sources = self._export_pages()

            generate.export_section2(
                export_dir,
                canonical,
                pages,
                sources,
                REPO_ROOT / "kernel/src",
                ABI_HEADER,
                trusted_root=root,
            )

            current = json.loads((export_dir / "manifest.json").read_text())
            generated = {page["markdown"] for page in current["pages"]}
            self.assertEqual(current["count"], 70)
            self.assertEqual(len(generated), 70)
            self.assertTrue(all((export_dir / name).is_file() for name in generated))
            self.assertFalse((export_dir / "syscall-0-stale.md").exists())
            self.assertFalse((export_dir / "syscall-0-stale-link.md").exists())
            self.assertFalse((export_dir / "syscall-0-fake-0.md").is_symlink())
            self.assertTrue((export_dir / "syscall-0-fake-0.md").is_file())
            self.assertEqual(sentinel.read_text(), "sentinel")
            self.assertTrue((export_dir / "notes.md").exists())
            self.assertTrue((export_dir / "syscall-9-custom.md").exists())
            self.assertFalse((outside / "escape.md").exists())

    def test_export_tolerates_missing_or_malformed_manifest(self):
        cases = {
            "missing": None,
            "null-page": {"pages": [None]},
            "non-list-pages": {"pages": {}},
            "string-pages": {"pages": "bad"},
        }
        for label, manifest in cases.items():
            with self.subTest(label=label):
                with tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    export_dir = root / "section2"
                    export_dir.mkdir()
                    (export_dir / "notes.md").write_text("notes")
                    (export_dir / "syscall-9-custom.md").write_text("custom")
                    if manifest is not None:
                        (export_dir / "manifest.json").write_text(json.dumps(manifest))
                    canonical, pages, sources = self._export_pages()

                    generate.export_section2(
                        export_dir,
                        canonical,
                        pages,
                        sources,
                        REPO_ROOT / "kernel/src",
                        ABI_HEADER,
                        trusted_root=root,
                    )

                    current = json.loads((export_dir / "manifest.json").read_text())
                    generated = {page["markdown"] for page in current["pages"]}
                    self.assertEqual(current["count"], 70)
                    self.assertEqual(len(generated), 70)
                    self.assertTrue(all((export_dir / name).is_file() for name in generated))
                    self.assertTrue((export_dir / "notes.md").exists())
                    self.assertTrue((export_dir / "syscall-9-custom.md").exists())

    def test_export_publication_failure_matrix_preserves_active_generation(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            export_dir = root / "section2"
            canonical, pages, sources = self._export_pages(count=70, version="old")
            generate.export_section2(
                export_dir,
                canonical,
                pages,
                sources,
                REPO_ROOT / "kernel/src",
                ABI_HEADER,
                trusted_root=root,
            )
            snapshot = {
                path.name: path.read_bytes()
                for path in export_dir.iterdir()
                if path.is_file()
            }
            generated = [f"syscall-{index}-fake-{index}.md" for index in range(70)]
            _, updated, _ = self._export_pages(count=70, version="new")
            original_replace = generate.os.replace

            for target in (generated[0], generated[1], generated[35], generated[-1], "manifest.json"):
                with self.subTest(target=target):
                    def fail_replace(src, dst, *, src_dir_fd=None, dst_dir_fd=None):
                        if dst == target:
                            raise OSError("injected replacement failure")
                        return original_replace(
                            src, dst, src_dir_fd=src_dir_fd, dst_dir_fd=dst_dir_fd
                        )

                    with patch.object(generate.os, "replace", side_effect=fail_replace):
                        with self.assertRaises(OSError):
                            generate.export_section2(
                                export_dir,
                                canonical,
                                updated,
                                sources,
                                REPO_ROOT / "kernel/src",
                                ABI_HEADER,
                                trusted_root=root,
                            )
                    self.assertEqual(
                        {
                            path.name: path.read_bytes()
                            for path in export_dir.iterdir()
                            if path.is_file()
                        },
                        snapshot,
                    )
                    self.assertEqual(
                        [path for path in root.iterdir() if path.name.startswith(".astia-stage-")],
                        [],
                    )

            with patch.object(
                generate,
                "exchange_directories",
                side_effect=OSError("injected activation failure"),
            ):
                with self.assertRaises(OSError):
                    generate.export_section2(
                        export_dir,
                        canonical,
                        updated,
                        sources,
                        REPO_ROOT / "kernel/src",
                        ABI_HEADER,
                        trusted_root=root,
                    )
            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in export_dir.iterdir()
                    if path.is_file()
                },
                snapshot,
            )

            generate.export_section2(
                export_dir,
                canonical,
                updated,
                sources,
                REPO_ROOT / "kernel/src",
                ABI_HEADER,
                trusted_root=root,
            )
            current = json.loads((export_dir / "manifest.json").read_text())
            self.assertEqual(current["count"], 70)
            self.assertEqual(len(list(export_dir.glob("syscall-*.md"))), 70)

    def test_man_publication_failure_matrix_preserves_active_generation(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            output = root / "man7"
            old_files = {
                "nodivia.css": "old css",
                "index.html": "old index",
                "io_setup.2.html": "old page",
                "old.2.html": "old stale",
            }
            new_files = {
                "nodivia.css": "new css",
                "index.html": "new index",
                "io_setup.2.html": "new page",
            }

            with generate.TransactionalDirectory.begin(
                output, root, generate.MAN7_MANIFEST, generate.read_owned_files
            ) as transaction:
                for name, content in old_files.items():
                    transaction.output.write_atomic(name, content)
                generate.write_man_manifest(transaction.output, set(old_files))
                transaction.commit()

            (output / "custom.2.html").write_text("custom")
            (output / "architecture-custom.html").write_text("custom")
            (output / "pl").mkdir()
            (output / "pl" / "my-notes.7.html").write_text("notes")
            snapshot = {
                path.name: path.read_bytes()
                for path in output.iterdir()
                if path.is_file()
            }

            original_replace = generate.os.replace

            def publish(target: str | None = None, activation: bool = False):
                def fail_replace(src, dst, *, src_dir_fd=None, dst_dir_fd=None):
                    if dst == target:
                        raise OSError("injected replacement failure")
                    return original_replace(
                        src, dst, src_dir_fd=src_dir_fd, dst_dir_fd=dst_dir_fd
                    )

                if activation:
                    context = patch.object(
                        generate,
                        "exchange_directories",
                        side_effect=OSError("injected activation failure"),
                    )
                else:
                    context = patch.object(
                        generate.os, "replace", side_effect=fail_replace
                    )
                with context:
                    with generate.TransactionalDirectory.begin(
                        output,
                        root,
                        generate.MAN7_MANIFEST,
                        generate.read_owned_files,
                    ) as transaction:
                        for name, content in new_files.items():
                            transaction.output.write_atomic(name, content)
                        generate.write_man_manifest(transaction.output, set(new_files))
                        transaction.commit()

            for target in ("nodivia.css", "index.html", "io_setup.2.html", generate.MAN7_MANIFEST):
                with self.subTest(target=target):
                    with self.assertRaises(OSError):
                        publish(target=target)
                    self.assertEqual(
                        {
                            path.name: path.read_bytes()
                            for path in output.iterdir()
                            if path.is_file()
                        },
                        snapshot,
                    )
                    self.assertEqual(
                        [path for path in root.iterdir() if path.name.startswith(".astia-stage-")],
                        [],
                    )

            with self.assertRaises(OSError):
                publish(activation=True)
            self.assertEqual(
                {
                    path.name: path.read_bytes()
                    for path in output.iterdir()
                    if path.is_file()
                },
                snapshot,
            )

            with generate.TransactionalDirectory.begin(
                output, root, generate.MAN7_MANIFEST, generate.read_owned_files
            ) as transaction:
                for name, content in new_files.items():
                    transaction.output.write_atomic(name, content)
                generate.write_man_manifest(transaction.output, set(new_files))
                transaction.commit()

            self.assertEqual((output / "nodivia.css").read_text(), "new css")
            self.assertEqual((output / "index.html").read_text(), "new index")
            self.assertEqual((output / "io_setup.2.html").read_text(), "new page")
            self.assertFalse((output / "old.2.html").exists())
            self.assertEqual((output / "custom.2.html").read_text(), "custom")
            self.assertEqual((output / "architecture-custom.html").read_text(), "custom")
            self.assertEqual((output / "pl" / "my-notes.7.html").read_text(), "notes")


class MarkdownFenceTest(unittest.TestCase):
    def test_tilde_fence_renders_code_block_and_keeps_content_verbatim(self):
        markdown = (
            "~~~sh\n"
            "echo '# not a heading'\n"
            "[link](https://example.test)\n"
            "~~~\n"
        )
        _, body = generate.markdown_page(markdown, "fence")
        self.assertEqual(
            body,
            '<pre><code class="language-sh">'
            "echo '# not a heading'\n[link](https://example.test)"
            "</code></pre>",
        )
        self.assertNotIn("~~~", body)

    def test_tilde_fence_requires_a_long_enough_closing_run(self):
        markdown = "~~~~\n~~~\nbody\n~~~~\n"
        _, body = generate.markdown_page(markdown, "fence")
        self.assertEqual(body, "<pre><code>~~~\nbody</code></pre>")

    def test_mismatched_fence_character_does_not_close(self):
        markdown = "~~~\n```\nbody\n~~~\n"
        _, body = generate.markdown_page(markdown, "fence")
        self.assertEqual(body, "<pre><code>```\nbody</code></pre>")

    def test_backtick_fence_containing_shorter_backtick_run_is_content(self):
        markdown = "````\n```\nbody\n````\n"
        _, body = generate.markdown_page(markdown, "fence")
        self.assertEqual(body, "<pre><code>```\nbody</code></pre>")

    def test_indented_fence_in_list_item_strips_item_indentation(self):
        markdown = "- item\n\n  ~~~\n  body\n  ~~~\n"
        _, body = generate.markdown_page(markdown, "fence")
        self.assertEqual(
            body,
            "<ul><li>item</li></ul><pre><code>body</code></pre>",
        )

    def test_indented_fence_in_nested_list_item_is_recognized(self):
        markdown = "- outer\n  - inner\n    ~~~\n    body\n    ~~~\n"
        _, body = generate.markdown_page(markdown, "fence")
        self.assertEqual(
            body,
            "<ul><li>outer</li><li>inner</li></ul>"
            "<pre><code>body</code></pre>",
        )

    def test_unclosed_tilde_fence_extends_to_end_of_document(self):
        markdown = "~~~sh\necho hi\n# still code\n"
        _, body = generate.markdown_page(markdown, "fence")
        self.assertEqual(
            body,
            '<pre><code class="language-sh">echo hi\n# still code</code></pre>',
        )

    def test_indented_code_block_does_not_open_a_fence(self):
        markdown = "    ```\n    body\n    ```\n"
        _, body = generate.markdown_page(markdown, "fence")
        self.assertNotIn("<pre>", body)

    def test_backtick_fence_info_string_cannot_contain_a_backtick(self):
        markdown = "``` foo`bar\nbody\n"
        _, body = generate.markdown_page(markdown, "fence")
        self.assertNotIn("<pre>", body)


class MarkdownTableTest(unittest.TestCase):
    def test_two_column_table_renders_table_structure(self):
        markdown = "| Name | Value |\n| --- | --- |\n| alpha | 1 |\n"
        _, body = generate.markdown_page(markdown, "table")
        self.assertEqual(
            body,
            "<table><thead><tr><th>Name</th><th>Value</th></tr></thead>"
            "<tbody><tr><td>alpha</td><td>1</td></tr></tbody></table>",
        )

    def test_alignment_inline_code_and_link_cells(self):
        markdown = (
            "| Left | Center | Right |\n"
            "|:--|:-:|--:|\n"
            "| `code` | [docs](https://example.test/a_b?x=1&y=2) | plain |\n"
        )
        _, body = generate.markdown_page(markdown, "table")
        self.assertIn('<th style="text-align: left">Left</th>', body)
        self.assertIn('<th style="text-align: center">Center</th>', body)
        self.assertIn('<th style="text-align: right">Right</th>', body)
        self.assertIn('<td style="text-align: left"><code>code</code></td>', body)
        self.assertIn(
            '<td style="text-align: center">'
            '<a href="https://example.test/a_b?x=1&amp;y=2">docs</a></td>',
            body,
        )
        self.assertIn('<td style="text-align: right">plain</td>', body)

    def test_escaped_pipe_stays_inside_its_cell(self):
        markdown = "| Expr | Meaning |\n| --- | --- |\n| a \\| b | either |\n"
        _, body = generate.markdown_page(markdown, "table")
        self.assertIn("<td>a | b</td><td>either</td>", body)
        self.assertEqual(body.count("<td>"), 2)

    def test_cell_starting_with_dot_is_rendered_as_text(self):
        markdown = "| Token | Kind |\n| --- | --- |\n| .hidden | directive |\n"
        _, body = generate.markdown_page(markdown, "table")
        self.assertIn("<td>.hidden</td><td>directive</td>", body)
        self.assertNotIn("<ul>", body)
        self.assertNotIn("<ol>", body)

    def test_surrounding_text_and_non_tables_are_unchanged(self):
        markdown = (
            "Intro text.\n"
            "| A | B |\n"
            "| --- | --- |\n"
            "| 1 | 2 |\n"
            "Outro text.\n"
            "\n"
            "a | b\n"
        )
        _, body = generate.markdown_page(markdown, "table")
        self.assertTrue(body.startswith("<p>Intro text.</p><table>"))
        self.assertIn("</table><p>Outro text.</p><p>a | b</p>", body)

    def test_fenced_table_source_is_not_rendered_as_a_table(self):
        markdown = "```\n| A | B |\n| --- | --- |\n| 1 | 2 |\n```\n"
        _, body = generate.markdown_page(markdown, "table")
        self.assertNotIn("<table>", body)
        self.assertIn("| A | B |", body)


class MarkdownLinkTest(unittest.TestCase):
    def test_inline_link_renders_text_and_href(self):
        markdown = "See [the docs](https://example.test/guide) for details.\n"
        _, body = generate.markdown_page(markdown, "links")
        self.assertEqual(
            body,
            '<p>See <a href="https://example.test/guide">the docs</a> '
            "for details.</p>",
        )
        self.assertNotIn("](https://example.test/guide)", body)

    def test_reference_link_resolves_through_its_definition(self):
        markdown = "See [the API][api].\n\n[api]: https://example.test/api\n"
        _, body = generate.markdown_page(markdown, "links")
        self.assertIn('<a href="https://example.test/api">the API</a>', body)
        self.assertNotIn("[api]", body)

    def test_link_with_title_keeps_escaped_title_attribute(self):
        markdown = '[guide](https://example.test "Guide & reference")\n'
        _, body = generate.markdown_page(markdown, "links")
        self.assertEqual(
            body,
            '<p><a href="https://example.test" '
            'title="Guide &amp; reference">guide</a></p>',
        )

    def test_bare_autolink_renders_anchor(self):
        markdown = "Contact <https://example.test/contact>.\n"
        _, body = generate.markdown_page(markdown, "links")
        self.assertEqual(
            body,
            '<p>Contact <a href="https://example.test/contact">'
            "https://example.test/contact</a>.</p>",
        )

    def test_link_inside_code_fence_stays_literal(self):
        markdown = "```markdown\n[the docs](https://example.test/guide)\n```\n"
        _, body = generate.markdown_page(markdown, "links")
        self.assertIn("[the docs](https://example.test/guide)", body)
        self.assertNotIn("<a ", body)

    def test_fragment_link_keeps_anchor(self):
        markdown = "See [details](#usage).\n"
        _, body = generate.markdown_page(markdown, "links")
        self.assertEqual(body, '<p>See <a href="#usage">details</a>.</p>')

    def test_overview_cross_link_rewrites_to_generated_page_with_fragment(self):
        names = frozenset({"acpi", "pci"})
        self.assertEqual(
            generate.resolve_overview_link(
                "acpi.md#pci-mcfg-and-ecam", "docs/7/pci.md", names
            ),
            "acpi.7.html#pci-mcfg-and-ecam",
        )
        self.assertEqual(
            generate.resolve_overview_link("../../README.md", "docs/7/acpi.md", names),
            "https://github.com/arlirad/astia/blob/main/README.md",
        )

    def test_overview_pages_apply_cross_link_resolution(self):
        records = (
            {
                "name": "acpi",
                "path": "docs/7/acpi.md",
                "markdown": "# acpi(7)\n\n## PCI MCFG and ECAM\n\nText.\n",
            },
            {
                "name": "pci",
                "path": "docs/7/pci.md",
                "markdown": "# pci(7)\n\n[acpi](acpi.md#pci-mcfg-and-ecam)\n",
            },
        )
        pages = {name: body for name, _, body in generate.overview_pages(records)}
        self.assertIn(
            '<a href="acpi.7.html#pci-mcfg-and-ecam">acpi</a>',
            pages["pci"],
        )
        self.assertIn(
            '<h2 id="pci-mcfg-and-ecam">PCI MCFG and ECAM</h2>',
            pages["acpi"],
        )


class LinkValidatorTest(unittest.TestCase):
    def setUp(self):
        self._temporary = tempfile.TemporaryDirectory()
        self.root = Path(self._temporary.name)
        self.docs = self.root / "docs"
        self.docs.mkdir()
        self.source = Path("docs/page.md")

    def tearDown(self):
        self._temporary.cleanup()

    def _write(self, name, content):
        path = self.docs / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content)
        return path

    def _target(self, content="# Target\n\n## Details Here\n"):
        self._write("target.md", content)

    def _check(self, markdown):
        self._write("page.md", markdown)
        docs_manifest._check_links(markdown, self.source, self.root)

    def _assert_invalid(self, markdown):
        with self.assertRaises(docs_manifest.DocsValidationError):
            self._check(markdown)

    def _assert_invalid_with_message(self, markdown, message):
        with self.assertRaises(docs_manifest.DocsValidationError) as error:
            self._check(markdown)
        self.assertIn(message, str(error.exception))

    def test_reference_link_is_validated(self):
        self._target()
        self._check("# Page\n\n[API][api]\n\n[api]: target.md\n")

    def test_reference_link_with_missing_definition_is_rejected(self):
        self._assert_invalid("# Page\n\n[API][missing]\n")

    def test_collapsed_reference_uses_link_text(self):
        self._target()
        self._check("# Page\n\n[target][]\n\n[target]: target.md\n")

    def test_shortcut_reference_uses_definition(self):
        self._target()
        self._check("# Page\n\nSee [target].\n\n[target]: target.md\n")

    def test_undefined_shortcut_is_literal_text(self):
        self._check("# Page\n\nSee [not a reference].\n")

    def test_reference_image_is_validated(self):
        self._write("pixel.png", "png")
        self._check("# Page\n\n![diagram][img]\n\n[img]: pixel.png\n")

    def test_reference_image_with_missing_definition_is_rejected(self):
        self._assert_invalid("# Page\n\n![diagram][missing]\n")

    def test_duplicate_definition_is_rejected(self):
        self._target()
        self._assert_invalid(
            "# Page\n\n[target][a]\n\n[a]: target.md\n[a]: target.md\n"
        )

    def test_unused_definition_is_rejected(self):
        self._target()
        self._assert_invalid("# Page\n\nno links\n\n[unused]: target.md\n")

    def test_fenced_links_are_ignored(self):
        self._check(
            "# Page\n\n"
            "```markdown\n"
            "[broken](missing.md)\n"
            "[broken][missing]\n"
            "[dup]: one.md\n"
            "[dup]: two.md\n"
            "```\n"
        )

    def test_inline_code_links_are_ignored(self):
        self._check(
            "# Page\n\n"
            "`[broken](missing.md)`\n"
            "`[broken][missing]`\n"
        )

    def test_inline_fragment_is_validated(self):
        self._target()
        self._check("# Page\n\n[details](target.md#details-here)\n")

    def test_inline_missing_fragment_is_rejected(self):
        self._target()
        self._assert_invalid("# Page\n\n[details](target.md#absent)\n")

    def test_reference_fragment_is_validated(self):
        self._target()
        self._check("# Page\n\n[details][ref]\n\n[ref]: target.md#details-here\n")

    def test_reference_missing_fragment_is_rejected(self):
        self._target()
        self._assert_invalid("# Page\n\n[details][ref]\n\n[ref]: target.md#absent\n")

    def test_repository_blob_link_is_validated(self):
        self._target()
        self._check(
            "# Page\n\n[target](https://github.com/arlirad/astia/blob/main/docs/target.md)\n"
        )

    def test_repository_blob_fragment_is_validated(self):
        self._target()
        self._check(
            "# Page\n\n[details](https://github.com/arlirad/astia/blob/main/docs/target.md#details-here)\n"
        )

    def test_repository_blob_missing_fragment_is_rejected(self):
        self._target()
        url = (
            "https://github.com/arlirad/astia/blob/main/docs/target.md#absent"
        )
        with self.assertRaises(docs_manifest.DocsValidationError) as error:
            self._check(f"# Page\n\n[details]({url})\n")
        self.assertIn("#absent", str(error.exception))
        self.assertIn("target.md", str(error.exception))

    def test_repository_blob_fragment_uses_unique_heading_anchors(self):
        self._target("# Target\n\n## Usage\n\n## Usage\n")
        self._check(
            "# Page\n\n"
            "[second](https://github.com/arlirad/astia/blob/main/docs/target.md#usage-1)\n"
        )

    def test_repository_blob_missing_file_is_rejected(self):
        self._assert_invalid(
            "# Page\n\n[gone](https://github.com/arlirad/astia/blob/main/docs/gone.md)\n"
        )

    def test_repository_tree_link_is_validated(self):
        (self.docs / "nested").mkdir()
        self._check(
            "# Page\n\n[tree](https://github.com/arlirad/astia/tree/main/docs/nested)\n"
        )

    def test_repository_tree_missing_path_is_rejected(self):
        self._assert_invalid(
            "# Page\n\n[tree](https://github.com/arlirad/astia/tree/main/docs/gone)\n"
        )

    def test_repository_tree_fragment_is_skipped_with_reason(self):
        (self.docs / "nested").mkdir()
        url = "https://github.com/arlirad/astia/tree/main/docs/nested#absent"
        self._check(f"# Page\n\n[tree]({url})\n")
        link = docs_manifest.GITHUB_REPOSITORY_LINK.fullmatch(url)
        assert link is not None
        self.assertEqual(
            docs_manifest._repository_fragment_skip_reason(
                link, self.docs / "nested"
            ),
            docs_manifest.GITHUB_LINK_SKIPPED_TREE_FRAGMENT,
        )

    def test_external_repository_blob_link_is_ignored(self):
        url = "https://github.com/other/project/blob/main/docs/gone.md"
        self._check(f"# Page\n\n[other]({url})\n")
        link = docs_manifest.GITHUB_REPOSITORY_LINK.fullmatch(url)
        assert link is not None
        self.assertEqual(
            docs_manifest._repository_link_skip_reason(link, self.root),
            docs_manifest.GITHUB_LINK_SKIPPED_EXTERNAL,
        )

    def test_repository_revision_not_checked_out_is_skipped_with_reason(self):
        url = (
            "https://github.com/arlirad/astia/blob/0123456789abcdef/"
            "docs/gone.md#absent"
        )
        self._check(f"# Page\n\n[commit]({url})\n")
        link = docs_manifest.GITHUB_REPOSITORY_LINK.fullmatch(url)
        assert link is not None
        self.assertEqual(
            docs_manifest._repository_link_skip_reason(link, self.root),
            docs_manifest.GITHUB_LINK_SKIPPED_REVISION,
        )

    def test_repository_release_tag_is_skipped_with_reason(self):
        url = (
            "https://github.com/arlirad/astia/blob/v1.2.3/"
            "docs/gone.md#absent"
        )
        self._check(f"# Page\n\n[tag]({url})\n")
        link = docs_manifest.GITHUB_REPOSITORY_LINK.fullmatch(url)
        assert link is not None
        self.assertEqual(
            docs_manifest._repository_link_skip_reason(link, self.root),
            docs_manifest.GITHUB_LINK_SKIPPED_REVISION,
        )

    def test_repository_non_markdown_fragment_is_skipped_with_reason(self):
        self._write("script.sh", "echo hi\n")
        url = "https://github.com/arlirad/astia/blob/main/docs/script.sh#L1"
        self._check(f"# Page\n\n[line]({url})\n")
        link = docs_manifest.GITHUB_REPOSITORY_LINK.fullmatch(url)
        assert link is not None
        self.assertEqual(
            docs_manifest._repository_fragment_skip_reason(
                link, self.docs / "script.sh"
            ),
            docs_manifest.GITHUB_LINK_SKIPPED_NON_MARKDOWN_FRAGMENT,
        )

    def test_self_fragment_link_is_validated(self):
        self._check("# Page\n\n## Local Section\n\n[jump](#local-section)\n")

    def test_missing_self_fragment_is_rejected(self):
        self._assert_invalid("# Page\n\n## Local Section\n\n[jump](#absent)\n")

    def test_missing_fragment_is_distinct_from_missing_file(self):
        self._target()
        with self.assertRaises(docs_manifest.DocsValidationError) as fragment:
            self._check("# Page\n\n[x](target.md#absent)\n")
        self.assertIn("link fragment", str(fragment.exception))
        with self.assertRaises(docs_manifest.DocsValidationError) as missing:
            self._check("# Page\n\n[x](absent.md#details-here)\n")
        self.assertIn("link target does not exist", str(missing.exception))

    def test_empty_inline_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n[broken]()\n",
            "page.md:3: link destination is empty",
        )

    def test_whitespace_inline_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n[broken](   )\n",
            "page.md:3: link destination is empty",
        )

    def test_empty_angle_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n[broken](<>)\n",
            "page.md:3: link destination is empty",
        )

    def test_whitespace_angle_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n[broken](<  >)\n",
            "page.md:3: link destination is empty",
        )

    def test_quoted_whitespace_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n[broken](\"  \")\n",
            "page.md:3: link destination is empty",
        )

    def test_single_quoted_whitespace_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n[broken]('  ')\n",
            "page.md:3: link destination is empty",
        )

    def test_title_only_link_is_rejected(self):
        self._assert_invalid("# Page\n\n[broken]( \"Title\")\n")

    def test_empty_image_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n![diagram]()\n",
            "page.md:3: link destination is empty",
        )

    def test_empty_angle_image_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n![diagram](<>)\n",
            "page.md:3: link destination is empty",
        )

    def test_empty_reference_definition_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n[broken][ref]\n\n[ref]: <>\n",
            "page.md:5: link reference definition [ref] has an empty destination",
        )

    def test_bare_empty_reference_definition_destination_is_rejected(self):
        self._assert_invalid_with_message(
            "# Page\n\n[broken][ref]\n\n[ref]:\n",
            "page.md:5: link reference definition [ref] has an empty destination",
        )

    def test_top_of_page_link_is_accepted(self):
        self._check("# Page\n\n[top](#)\n")

    def test_empty_text_top_of_page_link_is_accepted(self):
        self._check("# Page\n\n[](#)\n")

    def test_fragment_only_destination_is_accepted(self):
        self._check("# Page\n\n## Local Section\n\n[jump](#local-section)\n")

    def test_autolink_is_accepted(self):
        self._check("# Page\n\n<https://example.test/guide>\n")

    def test_destination_with_title_is_accepted(self):
        self._target()
        self._check('# Page\n\n[target](target.md "Target")\n')


class DocsSynopsisFenceTest(unittest.TestCase):
    def test_backtick_c_block_is_parsed(self):
        self.assertEqual(
            docs_manifest._fenced_block("```c\nint x;\n```"),
            ("c", "int x;"),
        )

    def test_tilde_c_block_is_parsed(self):
        self.assertEqual(
            docs_manifest._fenced_block("~~~c\nint x;\n~~~"),
            ("c", "int x;"),
        )

    def test_tilde_block_accepts_a_longer_closing_run(self):
        self.assertEqual(
            docs_manifest._fenced_block("~~~c\nint x;\n~~~~~"),
            ("c", "int x;"),
        )

    def test_tilde_block_requires_a_long_enough_closing_run(self):
        self.assertIsNone(docs_manifest._fenced_block("~~~~c\nint x;\n~~~"))

    def test_mismatched_fence_character_does_not_close(self):
        self.assertIsNone(docs_manifest._fenced_block("~~~c\nint x;\n```"))

    def test_backtick_fence_info_string_cannot_contain_a_backtick(self):
        self.assertIsNone(docs_manifest._fenced_block("```c`x\nint x;\n```"))


class DocsHeadingFenceTest(unittest.TestCase):
    def test_backtick_fenced_headings_do_not_satisfy(self):
        markdown = (
            "```markdown\n"
            "# fake(2)\n"
            "## SYNOPSIS\n"
            "int x;\n"
            "## DESCRIPTION\n"
            "text\n"
            "```\n"
        )
        with self.assertRaises(docs_manifest.DocsValidationError):
            docs_manifest._h1(markdown, "fake")
        self.assertIsNone(docs_manifest._section(markdown, "SYNOPSIS"))
        self.assertIsNone(docs_manifest._section(markdown, "DESCRIPTION"))

    def test_tilde_fenced_headings_do_not_satisfy(self):
        markdown = "~~~markdown\n# fake(2)\n## SYNOPSIS\ntext\n~~~\n"
        with self.assertRaises(docs_manifest.DocsValidationError):
            docs_manifest._h1(markdown, "fake")
        self.assertIsNone(docs_manifest._section(markdown, "SYNOPSIS"))

    def test_indented_fence_headings_do_not_satisfy(self):
        markdown = "   ```markdown\n   # fake(2)\n   ## SYNOPSIS\n   text\n   ```\n"
        with self.assertRaises(docs_manifest.DocsValidationError):
            docs_manifest._h1(markdown, "fake")
        self.assertIsNone(docs_manifest._section(markdown, "SYNOPSIS"))

    def test_nested_fence_headings_do_not_satisfy(self):
        markdown = (
            "````markdown\n"
            "```\n"
            "# fake(2)\n"
            "## SYNOPSIS\n"
            "```\n"
            "````\n"
        )
        with self.assertRaises(docs_manifest.DocsValidationError):
            docs_manifest._h1(markdown, "fake")
        self.assertIsNone(docs_manifest._section(markdown, "SYNOPSIS"))

    def test_inline_code_span_headings_do_not_satisfy(self):
        markdown = "Prose `span\n# fake(2)\n## SYNOPSIS\n## DESCRIPTION\n` trailing\n"
        with self.assertRaises(docs_manifest.DocsValidationError):
            docs_manifest._h1(markdown, "fake")
        self.assertIsNone(docs_manifest._section(markdown, "SYNOPSIS"))

    def test_real_headings_before_and_after_fences_satisfy(self):
        markdown = (
            "# real(2)\n"
            "\n"
            "```c\n"
            "# not a heading\n"
            "```\n"
            "\n"
            "## SYNOPSIS\n"
            "body\n"
            "## DESCRIPTION\n"
            "desc\n"
        )
        self.assertEqual(docs_manifest._h1(markdown, "real"), "real(2)")
        self.assertEqual(docs_manifest._section(markdown, "SYNOPSIS"), "body")
        self.assertEqual(docs_manifest._section(markdown, "DESCRIPTION"), "desc")

    def test_unterminated_fence_is_rejected(self):
        markdown = "# real(2)\n\n```c\nint x;\n## SYNOPSIS\n"
        with self.assertRaises(docs_manifest.DocsValidationError):
            docs_manifest._h1(markdown, "real")
        with self.assertRaises(docs_manifest.DocsValidationError):
            docs_manifest._section(markdown, "SYNOPSIS")

    def test_fenced_headings_do_not_contribute_anchors(self):
        markdown = "```\n# only\n```\n# only\n"
        self.assertEqual(docs_manifest._heading_slugs(markdown), ["only"])


class SyscallAbiParsingTest(unittest.TestCase):
    def _header(self, text: str) -> Path:
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        path = Path(directory.name) / "syscalls.h"
        path.write_text(text)
        return path

    def test_final_entry_without_trailing_comma_is_parsed(self):
        entries = docs_manifest.canonical_syscalls(
            self._header("enum {\n    SYS_FIRST = 0,\n    SYS_LAST = 1\n};\n")
        )
        self.assertEqual(entries, [(0, "first"), (1, "last")])

    def test_comments_attributes_and_line_breaks_are_parsed(self):
        entries = docs_manifest.canonical_syscalls(
            self._header(
                "enum {\n"
                "    /* SYS_GHOST = 7 */\n"
                "    [[deprecated]] SYS_FIRST // trailing comment\n"
                "        = 0,\n"
                "    SYS_LAST = 1\n"
                "};\n"
            )
        )
        self.assertEqual(entries, [(0, "first"), (1, "last")])

    def test_unparseable_enum_text_is_rejected(self):
        for header in (
            "enum {\n    SYS_FIRST = 0,\n    ???\n};\n",
            "enum {\n    SYS_FIRST = 0,\n    SYS_LAST = next\n};\n",
            "enum {\n    SYS_FIRST = 0,\n    SYS_LAST\n};\n",
            "enum {\n    SYS_FIRST = 0,\n",
            "enum {\n    FIRST = 0\n};\n",
        ):
            with self.subTest(header=header):
                with self.assertRaises(docs_manifest.DocsValidationError):
                    docs_manifest.canonical_syscalls(self._header(header))

    def test_kernel_syscall_missing_from_derived_list_is_detected(self):
        kernel = {"first": 0, "last": 1}
        complete = {
            name: value
            for value, name in docs_manifest.canonical_syscalls(
                self._header("enum {\n    SYS_FIRST = 0,\n    SYS_LAST = 1\n};\n")
            )
        }
        omitted = {
            name: value
            for value, name in docs_manifest.canonical_syscalls(
                self._header("enum {\n    SYS_FIRST = 0\n};\n")
            )
        }
        self.assertEqual(complete, kernel)
        self.assertEqual(sorted(set(kernel) - set(omitted)), ["last"])


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
"""Create deterministic, dependency-aware CTest shards from CTest's JSON listing."""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import subprocess
import sys
USERSPACE_LABELS = (
    # Host libc tests are already covered by Kernel CI; keep cross-libc tests
    # here through their dedicated "cross" label.
    "userspace|external|qemu|boot|cross|zsh|openssh|nano|"
    "ncurses|coreutils|sysutils"
)
# These harnesses need separate source/path-safety setup or interactive display.
EXCLUDED_TESTS = {
    # Rebuilds the whole package-installed image in a second build tree; the
    # package smoke workflow does that from a fresh checkout, once a night.
    "astia_dev_initrd_clean_build",
    "astia_posix_batch",
    "astia_zsh_pty_regression",
    "astia_zsh_signal_regression",
    "astia_vga_pvh_fallback",
}
BOOTSTRAP_COST_SECONDS = {
    # Seeded from a recent full userspace run until per-shard CTest history is
    # populated. The cache below replaces these estimates after each run.
    "astia_qemu_prepare": 5,
    "astia_urandom_fresh_boot": 135,
    "astia_initrd_boot": 70,
    "astia_initrd_boot_gzip": 69,
    "astia_initrd_boot_zstd": 68,
    "astia_chroot": 69,
    "astia_native_daemond_escalation": 64,
    "astia_native_daemond_service": 63,
    "astia_native_daemond_visibility": 62,
    "astia_production_init_exit": 20,
    "astia_grub_smp_boot": 10,
    "astia_grub_smp4_boot": 10,
    "astia_grub_framebuffer_boot": 10,
    "astia_native_daemond_missing_rc": 6,
    "astia_native_daemond_idle": 6,
    "astia_coreutils_qemu": 307,
    "astia_sysutils_qemu": 69,
    "astia_netctl_qemu": 73,
    "astia_curl_https_qemu": 43,
    "astia_ncurses_qemu_smoke": 3,
}


def property_map(test: dict) -> dict[str, object]:
    return {item["name"]: item.get("value") for item in test.get("properties", [])}


def as_names(value: object) -> list[str]:
    if value is None:
        return []
    if isinstance(value, list):
        return [str(item) for item in value]
    return [part for part in str(value).split(";") if part]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--test-dir", type=pathlib.Path, required=True)
    parser.add_argument("--shard", type=int, required=True)
    parser.add_argument("--shards", type=int, required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    parser.add_argument("--cost-data", type=pathlib.Path)
    args = parser.parse_args()
    if args.shards < 2 or not 0 <= args.shard < args.shards:
        parser.error("--shard must be in [0, --shards), and --shards must be >= 2")

    listing = subprocess.run(
        ["ctest", "--test-dir", str(args.test_dir), "--show-only=json-v1"],
        check=True,
        capture_output=True,
        text=True,
    )
    tests = json.loads(listing.stdout).get("tests", [])
    by_name = {test["name"]: test for test in tests}
    label_pattern = re.compile(USERSPACE_LABELS)
    measured_costs: dict[str, float] = {}
    if args.cost_data and args.cost_data.is_file():
        for line in args.cost_data.read_text(encoding="utf-8").splitlines():
            fields = line.split()
            if len(fields) >= 3 and fields[0] != "---":
                try:
                    measured_costs[fields[0]] = float(fields[-1])
                except ValueError:
                    continue

    # Component-owned suites (coreutils, sysutils, netctl, dhcpcd, daemond)
    # run in their own repositories' CI, which builds this tree and selects
    # them by name.  The integration tree keeps them buildable for local runs
    # but does not spend its shards on them.
    selected = {
        name
        for name, test in by_name.items()
        if name not in EXCLUDED_TESTS
        and "component"
        not in as_names(property_map(test).get("LABELS"))
        and label_pattern.search(" ".join(as_names(property_map(test).get("LABELS"))))
    }

    fixture_setup_names = {
        name
        for name, test in by_name.items()
        if property_map(test).get("FIXTURES_SETUP")
    }
    selected.difference_update(fixture_setup_names)

    dependencies = {
        name: set(as_names(property_map(test).get("DEPENDS")))
        for name, test in by_name.items()
    }

    def add_prerequisites(name: str, visited: set[str]) -> set[str]:
        if name in visited:
            return set()
        visited.add(name)
        prerequisites: set[str] = set()
        for dependency in dependencies.get(name, set()):
            if dependency not in by_name:
                continue
            prerequisites.add(dependency)
            prerequisites.update(add_prerequisites(dependency, visited))
        props = property_map(by_name[name])
        required_fixtures = set(as_names(props.get("FIXTURES_REQUIRED")))
        for setup_name, setup_test in by_name.items():
            setup_fixtures = set(
                as_names(property_map(setup_test).get("FIXTURES_SETUP"))
            )
            if required_fixtures & setup_fixtures:
                prerequisites.add(setup_name)
                prerequisites.update(add_prerequisites(setup_name, visited))
        return prerequisites

    test_prerequisites = {
        name: add_prerequisites(name, set())
        for name in selected
    }

    def test_weight(name: str) -> float:
        if name in measured_costs:
            return max(measured_costs[name], 0.1)
        if name in BOOTSTRAP_COST_SECONDS:
            return float(BOOTSTRAP_COST_SECONDS[name])
        props = property_map(by_name[name])
        labels = set(as_names(props.get("LABELS")))
        weight = 1.0
        if "qemu" in labels:
            weight = 3.0
        elif "cross" in labels or "build" in labels:
            weight = 15.0
        return weight

    shard_tests: list[set[str]] = [set() for _ in range(args.shards)]
    shard_weights = [0.0] * args.shards

    ordered_tests = sorted(
        selected,
        key=lambda name: (
            -(test_weight(name) + sum(
                test_weight(dependency)
                for dependency in test_prerequisites[name]
                if dependency in by_name
            )),
            name,
        ),
    )
    for name in ordered_tests:
        prerequisites = {
            dependency
            for dependency in test_prerequisites[name]
            if dependency in by_name
        }
        if name == "astia_nano_pty_smoke":
            destination = 0
        else:
            destination = min(
                range(args.shards),
                key=lambda index: shard_weights[index]
                + test_weight(name)
                + sum(
                    test_weight(dependency)
                    for dependency in prerequisites - shard_tests[index]
                ),
            )
        new_prerequisites = prerequisites - shard_tests[destination]
        shard_tests[destination].add(name)
        shard_tests[destination].update(prerequisites)
        shard_weights[destination] += test_weight(name) + sum(
            test_weight(dependency) for dependency in new_prerequisites
        )

    # Some QEMU tests consume generated ISOs without declaring a fixture or
    # explicit DEPENDS edge. Keep the shared artifact producer local to every
    # QEMU shard so those tests never rely on another shard's build products.
    qemu_prepare = "astia_qemu_prepare"
    if qemu_prepare in by_name:
        for names in shard_tests:
            has_qemu_test = any(
                "qemu" in set(as_names(property_map(by_name[name]).get("LABELS")))
                for name in names
                if name in by_name and name != qemu_prepare
            )
            if has_qemu_test:
                names.add(qemu_prepare)
                names.update(add_prerequisites(qemu_prepare, set()))

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        "".join(f"{name}\n" for name in sorted(shard_tests[args.shard])),
        encoding="utf-8",
    )
    print(
        json.dumps(
            {
                "shard": args.shard,
                "shards": args.shards,
                "test_count": len(shard_tests[args.shard]),
                "estimated_weight": shard_weights[args.shard],
                "tests_file": str(args.output),
            },
            sort_keys=True,
        )
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except subprocess.CalledProcessError as error:
        print(error.stderr or error.stdout, file=sys.stderr)
        raise SystemExit(error.returncode)

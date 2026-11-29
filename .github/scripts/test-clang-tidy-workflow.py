#!/usr/bin/env python3

import os
import pathlib
import re
import shlex
import subprocess
import sys
import tempfile


SCRIPTS = pathlib.Path(__file__).resolve().parent
WORKFLOW = SCRIPTS.parent / "workflows/clang-tidy.yml"
CHECKER = SCRIPTS / "check-clang-tidy.py"
SHELL_SEPARATORS = {"|", "||", "&&", ";"}
OPTION_PATTERN = re.compile(r"(?<!\S)(--[A-Za-z0-9][A-Za-z0-9_-]*)")


def checker_commands(workflow):
    lines = workflow.splitlines()
    for index, line in enumerate(lines):
        if "check-clang-tidy.py" not in line or line.lstrip().startswith("#"):
            continue
        command = [line]
        while command[-1].rstrip().endswith("\\"):
            index += 1
            command.append(lines[index])
        joined = " ".join(part.rstrip().rstrip("\\") for part in command)
        yield shlex.split(joined)


def checker_flags(command):
    try:
        start = next(
            index
            for index, token in enumerate(command)
            if token.endswith("check-clang-tidy.py")
        )
    except StopIteration:
        return set()
    flags = set()
    for token in command[start + 1 :]:
        if token in SHELL_SEPARATORS:
            break
        if token == "--":
            break
        if not token.startswith("--"):
            continue
        flag = token.split("=", 1)[0]
        if flag in {"--help"}:
            continue
        flags.add(flag)
    return flags


def workflow_flags(workflow):
    flags = set()
    for command in checker_commands(workflow):
        flags.update(checker_flags(command))
    return flags


def accepted_flags(checker):
    result = subprocess.run(
        [sys.executable, str(checker), "--help"],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=False,
    )
    assert result.returncode == 0, result.stdout
    flags = set()
    for line in result.stdout.splitlines():
        if line.lstrip().startswith("-"):
            flags.update(OPTION_PATTERN.findall(line))
    return flags


def assert_flags_accepted(used, accepted, origin):
    unsupported = sorted(used - accepted)
    assert not unsupported, (
        f"workflow passes flag(s) not accepted by {origin} checker: "
        + ", ".join(unsupported)
    )


def base_checker(base_sha, destination):
    root = subprocess.run(
        ["git", "rev-parse", "--show-toplevel"],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=True,
    ).stdout.strip()
    result = subprocess.run(
        ["git", "show", f"{base_sha}:.github/scripts/check-clang-tidy.py"],
        cwd=root,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=False,
    )
    assert result.returncode == 0, result.stderr.decode(errors="replace")
    destination.write_bytes(result.stdout)
    return destination


def test_checker_flags_exist_at_base():
    flags = workflow_flags(WORKFLOW.read_text(encoding="utf-8"))
    assert flags, "workflow does not invoke check-clang-tidy.py with flags"
    assert CHECKER.is_file(), f"missing head checker: {CHECKER}"
    assert_flags_accepted(flags, accepted_flags(CHECKER), "head")

    base_sha = os.environ.get("BASE_SHA", "").strip()
    if not base_sha:
        print("clang-tidy workflow test: base checker comparison skipped")
        return
    with tempfile.TemporaryDirectory(prefix="clang-tidy-base-") as directory:
        checker = base_checker(base_sha, pathlib.Path(directory) / "checker.py")
        assert_flags_accepted(
            flags, accepted_flags(checker), f"BASE_SHA {base_sha}"
        )


def main():
    workflow = WORKFLOW.read_text(encoding="utf-8")
    assert "pull_request_target" not in workflow
    assert "pull_request:" in workflow
    assert "merge_group:" in workflow
    assert "github.event.merge_group.base_sha" in workflow
    assert "permissions:\n  contents: read" in workflow
    assert "persist-credentials: false" in workflow
    assert 'git show "${BASE_SHA}:.github/scripts/check-clang-tidy.py"' in workflow
    assert 'git show "${BASE_SHA}:.github/scripts/clang-tidy-config.yml"' in workflow
    assert 'test -s "$RUNNER_TEMP/clang-tidy-trusted/check-clang-tidy.py"' in workflow
    assert 'test -s "$RUNNER_TEMP/clang-tidy-trusted/clang-tidy-config.yml"' in workflow
    assert "workflow_dispatch:" not in workflow
    test_checker_flags_exist_at_base()
    print("clang-tidy workflow test: passed")


if __name__ == "__main__":
    main()

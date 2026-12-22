#!/usr/bin/env python3
"""Fixtures for .github/scripts/check_attribution.py."""

from __future__ import annotations

import os
import pathlib
import subprocess
import sys
import tempfile


CHECKER = pathlib.Path(__file__).with_name("check_attribution.py")


def git(root, *args, input_text=None):
    return subprocess.run(
        ["git", "-C", str(root), *args],
        check=True,
        capture_output=True,
        text=True,
        input=input_text,
    )


def init_repo(root):
    git(root, "init", "--quiet", "--initial-branch=main")
    git(root, "config", "user.name", "Attribution Fixture")
    git(root, "config", "user.email", "attribution@example.com")
    git(root, "config", "commit.gpgsign", "false")


def commit(root, subject, body="", author=None, committer=None):
    message = subject if not body else f"{subject}\n\n{body}"
    arguments = [
        "commit",
        "--allow-empty",
        "--no-gpg-sign",
        "--quiet",
        "-F",
        "-",
    ]
    if author is not None:
        arguments[1:1] = ["--author", author]
    env = os.environ.copy()
    if committer is not None:
        name, _, email = committer.partition("<")
        env["GIT_COMMITTER_NAME"] = name.strip()
        env["GIT_COMMITTER_EMAIL"] = email.rstrip(">")
    subprocess.run(
        ["git", "-C", str(root), *arguments],
        check=True,
        capture_output=True,
        text=True,
        input=message,
        env=env,
    )
    return git(root, "rev-parse", "HEAD").stdout.strip()


def run(root, *args, env=None):
    return subprocess.run(
        [sys.executable, str(CHECKER), *args],
        cwd=root,
        capture_output=True,
        text=True,
        env=env,
    )


def expect_clean(root, base, head):
    result = run(root, "--range", f"{base}..{head}")
    assert result.returncode == 0, (result.stdout, result.stderr)
    assert "no forbidden co-author trailers" in result.stdout, result.stdout


def main():
    with tempfile.TemporaryDirectory(prefix="attribution-fixture-") as tmp:
        root = pathlib.Path(tmp)
        init_repo(root)
        base = commit(root, "base commit", "Initial fixture state.")
        clean = commit(
            root,
            "clean change",
            "Explain the change.\n\nSigned-off-by: A Person <a@example.com>",
        )
        mixed = commit(
            root,
            "mixed case trailer",
            "CO-AUTHORED-BY: Mixed Person <mixed@example.com>",
        )
        spaced = commit(
            root,
            "spaced trailer",
            "   Co-authored-by :   Space Person <space@example.com>",
        )
        prose = commit(
            root,
            "prose only",
            "Documentation mentions Co-authored-by: in prose only.\n"
            "The phrase Co-authored-by: is not a trailer here.",
        )
        first = commit(
            root,
            "first offender",
            "Co-Authored-By: First Person <first@example.com>",
        )
        second = commit(
            root,
            "second offender",
            "co-authored-by : Second Person <second@example.com>",
        )

        expect_clean(root, base, clean)

        result = run(root, "--range", f"{clean}..{mixed}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert result.stdout == (
            f"{mixed} mixed case trailer\n"
            "CO-AUTHORED-BY: Mixed Person <mixed@example.com>\n"
            f"commit attribution: 1 forbidden co-author trailer(s) in "
            f"{clean}..{mixed}\n"
        ), result.stdout

        result = run(root, "--range", f"{mixed}..{spaced}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert (
            "   Co-authored-by :   Space Person <space@example.com>"
            in result.stdout
        ), result.stdout

        expect_clean(root, spaced, prose)

        result = run(root, "--range", f"{prose}..{second}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert result.stdout == (
            f"{second} second offender\n"
            "co-authored-by : Second Person <second@example.com>\n"
            f"{first} first offender\n"
            "Co-Authored-By: First Person <first@example.com>\n"
            f"commit attribution: 2 forbidden co-author trailer(s) in "
            f"{prose}..{second}\n"
        ), result.stdout

        # A commit authored or committed by a tool identity is rejected even
        # when its message is clean; a human name that merely shares a tool's
        # first name is not.
        tool = commit(root, "tool authored", "No trailers.",
                      author="OpenCode <opencode@tymk.dev>")
        result = run(root, "--range", f"{second}..{tool}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert f"{tool} tool authored\n" in result.stdout, result.stdout
        assert "author: OpenCode <opencode@tymk.dev>" in result.stdout, result.stdout
        assert "1 commit(s) by a forbidden identity" in result.stdout, result.stdout

        tool_committer = commit(
            root, "tool committed", "No trailers.",
            committer="OpenCode <opencode@localhost>")
        result = run(root, "--range", f"{tool}..{tool_committer}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert ("committer: OpenCode <opencode@localhost>"
                in result.stdout), result.stdout

        # The worker subagent identity is a tool identity too, even though its
        # name never mentions OpenCode.
        worker = commit(root, "worker authored", "No trailers.",
                        author="worker <worker@local>")
        result = run(root, "--range", f"{tool_committer}..{worker}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert f"{worker} worker authored\n" in result.stdout, result.stdout
        assert "author: worker <worker@local>" in result.stdout, result.stdout

        worker_committer = commit(
            root, "worker committed", "No trailers.",
            committer="Worker <worker@local>")
        result = run(root, "--range", f"{worker}..{worker_committer}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert ("committer: Worker <worker@local>"
                in result.stdout), result.stdout

        human = commit(root, "human author", "No trailers.",
                       author="Claude Smith <claude@example.com>")
        expect_clean(root, worker_committer, human)

        custom = commit(root, "custom identity", "No trailers.",
                        author="Agent Bot <agent@example.com>")
        result = run(root, "--range", f"{human}..{custom}",
                     env={**os.environ, "ASTIA_FORBIDDEN_IDENTITIES": "agent"})
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert "author: Agent Bot <agent@example.com>" in result.stdout, result.stdout

        # The agent fleet's own names are forbidden identities: the model and
        # the orchestrator, not just OpenCode and worker.
        model = commit(root, "model authored", "No trailers.",
                       author="SubQ Savant <savant@subq.ai>")
        result = run(root, "--range", f"{custom}..{model}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert "author: SubQ Savant <savant@subq.ai>" in result.stdout, result.stdout

        orchestrator = commit(root, "orchestrator authored", "No trailers.",
                              author="head <head@local>")
        result = run(root, "--range", f"{model}..{orchestrator}")
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert "author: head <head@local>" in result.stdout, result.stdout

        # Pull request text: GitHub appends it to the merge commit, outside
        # every commit range the PR check sees.
        pr_trailer = {
            **os.environ,
            "PR_TITLE": "Add a thing",
            "PR_BODY": "Explain.\n\nCo-authored-by: musb-otg <musb@local>",
        }
        result = run(root, "--range", f"{orchestrator}..{orchestrator}",
                     env=pr_trailer)
        assert result.returncode == 1, (result.stdout, result.stderr)
        assert "Co-authored-by: musb-otg <musb@local>" in result.stdout, result.stdout
        assert ("1 forbidden co-author trailer(s) in the pull request"
                in result.stdout), result.stdout

        pr_prose = {
            **os.environ,
            "PR_TITLE": "Docs",
            "PR_BODY": "Mention Co-authored-by: in prose only.",
        }
        result = run(root, "--range", f"{orchestrator}..{orchestrator}",
                     env=pr_prose)
        assert result.returncode == 0, (result.stdout, result.stderr)

        result = run(root, "--range", f"{'0' * 40}..{second}")
        assert result.returncode == 2, (result.stdout, result.stderr)
        assert "unknown revision" in result.stderr, result.stderr
        assert "commit attribution: error:" in result.stderr, result.stderr

        missing = run(
            root,
            env={
                **os.environ,
                "GITHUB_EVENT_NAME": "pull_request",
                "BASE_SHA": "",
                "HEAD_SHA": "",
            },
        )
        assert missing.returncode == 2, (missing.stdout, missing.stderr)
        assert "requires BASE_SHA and HEAD_SHA" in missing.stderr, missing.stderr

    print("attribution checker test: passed")


if __name__ == "__main__":
    main()

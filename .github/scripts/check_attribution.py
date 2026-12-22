#!/usr/bin/env python3

from __future__ import annotations

import argparse
import dataclasses
import os
import re
import subprocess
import sys


TRAILER_RE = re.compile(r"^\s*co-authored-by\s*:\s*\S.*$", re.IGNORECASE)
# Identities that are tools, not people.  The name is compared after folding
# case and punctuation, so "OpenCode", "open code" and "open-code" all match;
# the address is matched the same way so opencode@host is caught even when the
# display name was changed.  "worker" covers the OpenCode worker subagent and
# its variants (worker-fast, Worker <worker@local>), which are not people.
# ASTIA_FORBIDDEN_IDENTITIES adds more, comma separated, without changing this
# file.
DEFAULT_FORBIDDEN_IDENTITIES = (
    "opencode",
    "worker",
    # The Astia agent fleet: orchestrator and subagent names, the model
    # vendor and the model.  Task-specific subagent names cannot be listed
    # here; they are caught by the co-author trailer rule.
    "subq",
    "savant",
    "head",
    "director",
    "auditor",
    "code-reviewer",
    "committer",
    "linter",
    "scout",
    "vision",
)
IDENTITY_SEPARATORS = re.compile(r"[^a-z0-9]+")
ZERO_SHA_RE = re.compile(r"^0{40,64}$")
WORKFLOW_EVENTS = ("pull_request", "merge_group")
GIT_TIMEOUT_SECONDS = 120


class RangeError(Exception):
    pass


@dataclasses.dataclass(frozen=True)
class Commit:
    sha: str
    author_name: str
    author_email: str
    committer_name: str
    committer_email: str
    subject: str
    body: str

    @property
    def message(self):
        return f"{self.subject}\n{self.body}"

    @property
    def author(self):
        return f"{self.author_name} <{self.author_email}>"

    @property
    def committer(self):
        return f"{self.committer_name} <{self.committer_email}>"


@dataclasses.dataclass(frozen=True)
class CommitRange:
    base: str
    head: str
    single: bool = False

    @property
    def label(self):
        return self.head if self.single else f"{self.base}..{self.head}"

    def revision_args(self):
        return [self.head] if self.single else [f"{self.base}..{self.head}"]


def git_result(args):
    try:
        return subprocess.run(
            ["git", *args],
            capture_output=True,
            text=True,
            timeout=GIT_TIMEOUT_SECONDS,
        )
    except FileNotFoundError as error:
        raise RangeError("git is not installed") from error
    except subprocess.TimeoutExpired as error:
        raise RangeError(f"git {' '.join(args)} timed out") from error


def git(args):
    result = git_result(args)
    if result.returncode != 0:
        message = result.stderr.strip() or result.stdout.strip() or "git failed"
        raise RangeError(message)
    return result.stdout


def resolve_commit(revision):
    result = git_result(
        ["rev-parse", "--verify", "--quiet", f"{revision}^{{commit}}"]
    )
    resolved = result.stdout.strip()
    if result.returncode != 0 or not resolved:
        raise RangeError(f"unknown revision {revision!r}")
    return resolved


def parent_range(head):
    try:
        parent = git(["rev-parse", "--verify", "--quiet", f"{head}^"]).strip()
    except RangeError:
        parent = ""
    if parent:
        return CommitRange(parent, head)
    return CommitRange(head, head, single=True)


def resolve_range(selector):
    if selector:
        base, separator, head = selector.partition("..")
        if not separator or not base or not head or ".." in head:
            raise RangeError(
                f"invalid --range {selector!r}; expected a BASE..HEAD range"
            )
        return CommitRange(resolve_commit(base), resolve_commit(head))

    event = os.environ.get("GITHUB_EVENT_NAME", "")
    base = os.environ.get("BASE_SHA", "").strip()
    head = os.environ.get("HEAD_SHA", "").strip()
    if event in WORKFLOW_EVENTS:
        if not base or not head:
            raise RangeError(f"{event} requires BASE_SHA and HEAD_SHA")
        return CommitRange(resolve_commit(base), resolve_commit(head))
    if base and not ZERO_SHA_RE.match(base):
        return CommitRange(resolve_commit(base), resolve_commit(head or "HEAD"))
    return parent_range(resolve_commit(head or "HEAD"))


def iter_commits(commit_range):
    output = git(
        [
            "log",
            "--no-show-signature",
            "--format=%H%x00%an%x00%ae%x00%cn%x00%ce%x00%s%x00%b%x00",
            *commit_range.revision_args(),
        ]
    )
    fields = output.split("\x00")
    index = 0
    while index + 6 < len(fields):
        sha = fields[index].strip("\n")
        if not sha:
            break
        yield Commit(
            sha=sha,
            author_name=fields[index + 1],
            author_email=fields[index + 2],
            committer_name=fields[index + 3],
            committer_email=fields[index + 4],
            subject=fields[index + 5],
            body=fields[index + 6],
        )
        index += 7


def find_trailers(message):
    return [
        line.rstrip() for line in message.splitlines() if TRAILER_RE.match(line)
    ]


def forbidden_identities():
    names = list(DEFAULT_FORBIDDEN_IDENTITIES)
    extra = os.environ.get("ASTIA_FORBIDDEN_IDENTITIES", "")
    names.extend(
        item.strip() for item in extra.split(",") if item.strip()
    )
    return tuple(
        IDENTITY_SEPARATORS.sub("", name).lower() for name in names if name
    )


def identity_matches(name, email, identities):
    folded_name = IDENTITY_SEPARATORS.sub("", name).lower()
    folded_email = IDENTITY_SEPARATORS.sub("", email).lower()
    return any(
        pattern and (pattern in folded_name or pattern in folded_email)
        for pattern in identities
    )


def find_forbidden_identities(commit, identities):
    matches = []
    if identity_matches(commit.author_name, commit.author_email, identities):
        matches.append(f"author: {commit.author}")
    if identity_matches(commit.committer_name, commit.committer_email, identities):
        matches.append(f"committer: {commit.committer}")
    return matches


def check_range(commit_range):
    identities = forbidden_identities()
    trailer_offenders = 0
    identity_offenders = 0
    for commit in iter_commits(commit_range):
        trailers = find_trailers(commit.message)
        bad_identities = find_forbidden_identities(commit, identities)
        if not trailers and not bad_identities:
            continue
        print(f"{commit.sha} {commit.subject}")
        for trailer in trailers:
            print(trailer)
        for identity in bad_identities:
            print(identity)
        trailer_offenders += len(trailers)
        if bad_identities:
            identity_offenders += 1
    status = 0
    if trailer_offenders:
        print(
            "commit attribution: "
            f"{trailer_offenders} forbidden co-author trailer(s) in "
            f"{commit_range.label}"
        )
        status = 1
    if identity_offenders:
        print(
            "commit attribution: "
            f"{identity_offenders} commit(s) by a forbidden identity in "
            f"{commit_range.label} ({', '.join(sorted(identities))})"
        )
        status = 1
    if status == 0:
        print(
            "commit attribution: no forbidden co-author trailers "
            f"in {commit_range.label}"
        )
    return status


def check_pull_request_text():
    """Reject attribution trailers in the pull request title and body.

    GitHub appends the pull request text to the merge commit, so a trailer
    written there lands on the target branch without ever appearing in a
    commit range the PR check looks at.
    """
    title = os.environ.get("PR_TITLE", "")
    body = os.environ.get("PR_BODY", "")
    text = "\n".join(part for part in (title, body) if part)
    trailers = find_trailers(text)
    if not trailers:
        return 0
    for trailer in trailers:
        print(f"pull request text: {trailer}")
    print(
        "commit attribution: "
        f"{len(trailers)} forbidden co-author trailer(s) in the pull request"
    )
    return 1


SELF_TEST_CASES = (
    (
        "clean message",
        "Explain the change.\n\nSigned-off-by: A Person <a@example.com>",
        (),
    ),
    (
        "mixed-case trailer",
        "Body text.\n\nCO-AUTHORED-BY: Real Person <person@example.com>",
        ("CO-AUTHORED-BY: Real Person <person@example.com>",),
    ),
    (
        "trailer with extra spaces",
        "Body text.\n\n   Co-authored-by :   Space Person <space@example.com>",
        ("   Co-authored-by :   Space Person <space@example.com>",),
    ),
    (
        "prose mentioning the phrase",
        "Documentation mentions Co-authored-by: in prose only.\n"
        "The phrase Co-authored-by: is not a trailer here.",
        (),
    ),
    (
        "multiple trailers",
        "Body text.\n\nCo-Authored-By: A Person <a@example.com>\n"
        "Signed-off-by: B Person <b@example.com>\n"
        "co-authored-by: C Person <c@example.com>",
        (
            "Co-Authored-By: A Person <a@example.com>",
            "co-authored-by: C Person <c@example.com>",
        ),
    ),
)


IDENTITY_SELF_TEST_CASES = (
    ("plain name", "OpenCode", "opencode@tymk.dev", True),
    ("spaced name", "open code", "someone@example.com", True),
    ("hyphenated name", "open-code", "someone@example.com", True),
    ("address only", "A Person", "opencode@localhost", True),
    ("worker name", "worker", "worker@local", True),
    ("worker variant", "Worker Fast", "worker-fast@example.com", True),
    ("model name", "SubQ Savant", "savant@subq.ai", True),
    ("model address", "A Person", "subq@localhost", True),
    ("orchestrator", "head", "head@local", True),
    ("human", "Claude Smith", "claude@example.com", False),
    ("unrelated", "Arlirad", "arlirad@nodivia.pl", False),
)


def run_self_test():
    failures = 0
    for name, body, expected in SELF_TEST_CASES:
        actual = tuple(find_trailers(body))
        if actual != expected:
            print(
                f"self-test {name}: expected {expected!r}, got {actual!r}",
                file=sys.stderr,
            )
            failures += 1
    identities = forbidden_identities()
    for name, author, email, expected in IDENTITY_SELF_TEST_CASES:
        actual = identity_matches(author, email, identities)
        if actual != expected:
            print(
                f"self-test {name}: expected {expected!r}, got {actual!r}",
                file=sys.stderr,
            )
            failures += 1
    if failures:
        print(f"commit attribution self-test: {failures} failure(s)", file=sys.stderr)
        return 1
    print("commit attribution self-test: passed")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Fail when a commit range carries a co-author trailer or was authored by a tool identity."
    )
    parser.add_argument(
        "--range",
        dest="selector",
        metavar="BASE..HEAD",
        help="check an explicit range instead of resolving one from the workflow env",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="run embedded trailer and identity fixtures without git",
    )
    args = parser.parse_args(argv)
    if args.self_test:
        return run_self_test()
    try:
        commit_range = resolve_range(args.selector)
        status = check_range(commit_range)
    except RangeError as error:
        print(f"commit attribution: error: {error}", file=sys.stderr)
        return 2
    return status | check_pull_request_text()


if __name__ == "__main__":
    sys.exit(main())

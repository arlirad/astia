"""Parse canonical syscall enumerations out of C and C++ headers."""

from __future__ import annotations

import re


class EnumParseError(ValueError):
    """Raised when an enumeration body cannot be parsed unambiguously."""


BLOCK_COMMENT = re.compile(r"/\*.*?\*/", re.S)
LINE_COMMENT = re.compile(r"//[^\n]*")
ATTRIBUTE = re.compile(r"\[\[.*?\]\]", re.S)
ENUM_DECLARATION = re.compile(r"\benum\b(?P<header>[^{};]*)\{")
DECLARED_NAME = re.compile(r"\s*(?:(?:class|struct)\s+)?([A-Za-z_][A-Za-z0-9_]*)")
ENUMERATOR = re.compile(
    r"(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*(?:=\s*(?P<value>.+))?", re.S
)
DECIMAL = re.compile(r"\d+")
SYSCALL_NAME = re.compile(r"\bSYS_[A-Z0-9_]+\b")
SYS_PREFIX = re.compile(r"SYS_([A-Z0-9_]+)")


def enum_bodies(text: str, *, source: str) -> list[tuple[str | None, str]]:
    """Return each enum's declared name (or None) and its body."""
    visible = LINE_COMMENT.sub("", BLOCK_COMMENT.sub("", text))
    bodies: list[tuple[str | None, str]] = []
    for match in ENUM_DECLARATION.finditer(visible):
        closing = visible.find("}", match.end())
        if closing == -1:
            raise EnumParseError(f"{source}: unterminated enumeration")
        declared = DECLARED_NAME.match(match.group("header"))
        body = visible[match.end() : closing]
        bodies.append((declared.group(1) if declared else None, body))
    return bodies


def parse_enumerators(
    body: str, *, source: str
) -> list[tuple[str, int | None]]:
    """Return every enumerated name with its explicit value, if any."""
    entries: list[tuple[str, int | None]] = []
    visible = LINE_COMMENT.sub("", BLOCK_COMMENT.sub("", body))
    for raw in ATTRIBUTE.sub("", visible).split(","):
        chunk = raw.strip()
        if not chunk:
            continue
        match = ENUMERATOR.fullmatch(chunk)
        if match is None:
            raise EnumParseError(f"{source}: cannot parse enumerator {chunk!r}")
        value: int | None = None
        if match.group("value") is not None:
            literal = match.group("value").strip()
            if DECIMAL.fullmatch(literal) is None:
                raise EnumParseError(
                    f"{source}: enumerator {match.group('name')!r} value "
                    f"{literal!r} is not a decimal integer"
                )
            value = int(literal)
        entries.append((match.group("name"), value))
    return entries


def resolve_values(
    entries: list[tuple[str, int | None]],
) -> list[tuple[str, int]]:
    """Fill implicit enumerator values by incrementing from the last one."""
    value = 0
    resolved: list[tuple[str, int]] = []
    for name, explicit in entries:
        if explicit is not None:
            value = explicit
        resolved.append((name, value))
        value += 1
    return resolved


def parse_syscall_table(text: str, *, source: str) -> list[tuple[int, str]]:
    """Return (id, name) for the single SYS_* enumeration in text."""
    bodies = [
        body
        for _, body in enum_bodies(text, source=source)
        if SYSCALL_NAME.search(body)
    ]
    if len(bodies) != 1:
        raise EnumParseError(
            f"{source}: expected exactly one syscall enumeration, found {len(bodies)}"
        )
    table: list[tuple[int, str]] = []
    for name, value in parse_enumerators(bodies[0], source=source):
        match = SYS_PREFIX.fullmatch(name)
        if match is None:
            raise EnumParseError(
                f"{source}: syscall enumeration entry {name!r} is not SYS_*"
            )
        if value is None:
            raise EnumParseError(f"{source}: syscall entry {name} has no explicit id")
        table.append((value, match.group(1)))
    return table

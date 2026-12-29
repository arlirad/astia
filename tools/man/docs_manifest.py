"""Load and validate the authored documentation manifest."""

from __future__ import annotations

from dataclasses import dataclass
from functools import lru_cache
import html
import json
from pathlib import Path
import re
import subprocess
from typing import Any

from syscall_enum import EnumParseError, parse_syscall_table

SECTION1_NAMES = (
    "basename",
    "cat",
    "chmod",
    "cp",
    "cut",
    "daemonctl",
    "dirname",
    "echo",
    "env",
    "false",
    "find",
    "grep",
    "head",
    "id",
    "ln",
    "login",
    "ls",
    "mkdir",
    "mv",
    "poweroff",
    "ps",
    "pwd",
    "readlink",
    "reboot",
    "rm",
    "sort",
    "tee",
    "touch",
    "true",
    "uname",
    "whoami",
    "wc",
)
SECTION1_SLUGS = {name: f"docs-{name}-1" for name in SECTION1_NAMES}
SECTION1_ALIASES = {name: f"docs-1-{name}" for name in SECTION1_NAMES}
SECTION7_NAMES = (
    "aio",
    "alarm",
    "exec",
    "rcu",
    "sigtimedwait",
    "spawnve",
    "task",
    "acpi",
    "architecture",
    "limits",
    "ext4",
    "initrd",
    "input",
    "module",
    "net",
    "pci",
    "semaphore",
    "signals",
    "strings",
    "syscall",
    "tty",
    "versioning",
)
SECTION7_SLUGS = {name: f"docs-{name}-7" for name in SECTION7_NAMES}
SECTION7_ALIASES = {
    "aio": ("docs-7-aio", "docs-async-audit"),
    "alarm": ("docs-7-alarm",),
    "exec": ("docs-7-exec",),
    "rcu": ("docs-7-rcu",),
    "sigtimedwait": ("docs-7-sigtimedwait",),
    "spawnve": ("docs-7-spawnve",),
    "task": ("docs-7-task",),
    "acpi": ("docs-7-acpi", "docs-acpi"),
    "architecture": (
        "docs-7-architecture",
        "docs-architecture-boundaries",
        "docs-architecture-includes",
    ),
    "limits": ("docs-7-limits", "docs-constant-audit"),
    "ext4": ("docs-7-ext4", "docs-ext4-kmod-design"),
    "initrd": ("docs-7-initrd", "docs-initrd-format"),
    "input": ("docs-7-input",),
    "module": ("docs-7-module", "docs-module-abi", "docs-module-abi-inventory"),
    "net": ("docs-7-net", "docs-net-subsystem"),
    "pci": ("docs-7-pci", "docs-pci-mmio"),
    "semaphore": ("docs-7-semaphore", "docs-semaphore"),
    "signals": ("docs-7-signals", "docs-signals"),
    "strings": ("docs-7-strings", "docs-strings"),
    "syscall": ("docs-7-syscall", "docs-syscall-handler-prototype"),
    "tty": ("docs-7-tty", "docs-tty-tiocsti", "docs-virtual-ttv0"),
    "versioning": ("docs-7-versioning", "docs-versioning"),
}
RAW_SYNOPSIS = "Raw kernel ABI. No public C wrapper declaration is provided for this syscall."
SECTION2_SUBSYSTEMS = ("abi", "dl", "fs", "mod", "proc")
PROC_CATEGORIES = ("core", "ipc", "memory", "process", "signal", "thread")
CATEGORY = re.compile(r"^[a-z0-9]+(?:[/-][a-z0-9]+)*$")
LINK = re.compile(
    r"!?\[[^\]]*\][ \t]*\([ \t]*(?P<destination><[^<>\n]*>|[^)\s]*)"
    r"(?:[ \t]+(?:\"[^\"]*\"|'[^']*'|\([^)\n]*\)))?[ \t]*\)"
)
QUOTED_BLANK_LINK = re.compile(
    r"!?\[[^\]]*\][ \t]*\([ \t]*(?P<quote>[\"'])[ \t]*(?P=quote)[ \t]*\)"
)
REFERENCE_DEFINITION = re.compile(
    r"^ {0,3}\[([^\]\n]+)\]:[ \t]*(<[^<>\n]*>|[^ \t\n]*)"
    r"(?:[ \t]+(?:\"[^\"]*\"|'[^']*'|\([^)\n]*\)))?[ \t]*$",
    re.M,
)
GITHUB_REPOSITORY_OWNER = "arlirad"
GITHUB_REPOSITORY_NAME = "astia"
PINNED_DOCUMENTATION_REVISION = "main"
GITHUB_REPOSITORY_LINK = re.compile(
    r"https?://(?:www\.)?github\.com/(?P<owner>[^/]+)/(?P<repository>[^/]+)/"
    r"(?P<kind>blob|tree)/(?P<revision>[^/?#]+)/(?P<path>[^?#]+)"
    r"(?:\?[^#]*)?(?:#(?P<fragment>.*))?"
)
GITHUB_LINK_SKIPPED_EXTERNAL = "external repository"
GITHUB_LINK_SKIPPED_REVISION = (
    "revision is not the pinned documentation revision or the checked-out branch"
)
GITHUB_LINK_SKIPPED_TREE_FRAGMENT = "tree URLs name directories, not documents"
GITHUB_LINK_SKIPPED_NON_MARKDOWN_FRAGMENT = (
    "fragments on non-Markdown files are not heading anchors"
)
REFERENCE_LINK = re.compile(r"(!?)\[([^\]\n]*)\](?:\[([^\]\n]*)\])?")
HEADING = re.compile(r"^\s*(#{1,6})\s+(.+?)\s*#*\s*$", re.M)
FENCE_OPEN = re.compile(r"^(?P<indent> *)(?P<fence>`{3,}|~{3,})(?P<info>.*)$")
INLINE_CODE = re.compile(r"(`+)((?:(?!\r?\n[ \t]*\r?\n).)+?)\1", re.S)


def _fence_open(line: str, max_indent: int = 3) -> tuple[str, int, str, int] | None:
    match = FENCE_OPEN.match(line)
    if match is None:
        return None
    indent = len(match.group("indent"))
    if indent > max_indent:
        return None
    fence = match.group("fence")
    info = match.group("info")
    if fence.startswith("`") and "`" in info:
        return None
    return fence[0], len(fence), info.strip(), indent


def _fence_closes(
    line: str, fence: tuple[str, int], max_indent: int = 3
) -> bool:
    character, length = fence
    return re.fullmatch(
        rf" {{0,{max_indent}}}{re.escape(character)}{{{length},}}[ \t]*", line
    ) is not None


def _fenced_block(text: str) -> tuple[str, str] | None:
    lines = text.splitlines()
    if not lines:
        return None
    opening = _fence_open(lines[0])
    if opening is None:
        return None
    character, length, info, _ = opening
    for index in range(1, len(lines)):
        if _fence_closes(lines[index], (character, length)):
            if any(line.strip() for line in lines[index + 1:]):
                return None
            return info, "\n".join(lines[1:index])
    return None


def _blank(text: str) -> str:
    return "".join("\n" if character == "\n" else " " for character in text)


def _blank_fences(markdown: str, *, require_terminated: bool = True) -> str:
    lines: list[str] = []
    fence: tuple[str, int] | None = None
    for line in markdown.splitlines(keepends=True):
        visible = line.rstrip("\r\n")
        opening = _fence_open(visible)
        if fence is None:
            if opening is not None:
                fence = opening[:2]
            lines.append(_blank(line) if fence is not None else line)
            continue
        lines.append(_blank(line))
        if _fence_closes(visible, fence):
            fence = None
    _require(not require_terminated or fence is None, "unterminated fenced code block")
    return "".join(lines)


def _blank_multiline_code_spans(markdown: str) -> str:
    blanked = markdown
    for match in INLINE_CODE.finditer(markdown):
        if "\n" not in match.group(0):
            continue
        start = markdown.find("\n", match.start()) + 1
        end = markdown.find("\n", match.end())
        end = len(markdown) if end == -1 else end
        blanked = blanked[:start] + _blank(markdown[start:end]) + blanked[end:]
    return blanked


def _visible_markdown(markdown: str, *, require_terminated: bool = True) -> str:
    return _blank_multiline_code_spans(
        _blank_fences(markdown, require_terminated=require_terminated)
    )


def _blank_code_spans(markdown: str) -> str:
    """Blank every inline code span: link syntax inside it is literal text."""
    blanked = markdown
    for match in INLINE_CODE.finditer(markdown):
        blanked = (
            blanked[: match.start()] + _blank(match.group(0)) + blanked[match.end() :]
        )
    return blanked


class DocsValidationError(ValueError):
    """Raised when authored documentation violates its contract."""


@dataclass(frozen=True)
class AuthoredDocs:
    section1: tuple[dict[str, Any], ...]
    section2: tuple[dict[str, Any], ...]
    section7: tuple[dict[str, Any], ...]

    @property
    def section1_by_name(self) -> dict[str, dict[str, Any]]:
        return {record["name"]: record for record in self.section1}

    @property
    def section2_by_name(self) -> dict[str, dict[str, Any]]:
        return {record["name"]: record for record in self.section2}

    @property
    def section7_by_name(self) -> dict[str, dict[str, Any]]:
        return {record["name"]: record for record in self.section7}


def _require(condition: bool, message: str) -> None:
    if not condition:
        raise DocsValidationError(message)


def _safe_relative(path: Any, label: str) -> Path:
    _require(isinstance(path, str) and bool(path), f"{label} must be a non-empty string")
    value = Path(path)
    _require(not value.is_absolute() and ".." not in value.parts, f"{label} is not repository-relative")
    return value


def _read(path: Path) -> str:
    _require(path.is_file(), f"missing authored document: {path}")
    return path.read_text()


def _h1(markdown: str, label: str) -> str:
    match = re.match(r"^#[ \t]+(.+?)[ \t]*$", _visible_markdown(markdown), re.M)
    _require(match is not None, f"{label} has no level-one heading")
    return match.group(1)


def _section(markdown: str, heading: str) -> str | None:
    visible = _visible_markdown(markdown)
    match = re.search(
        rf"^## {re.escape(heading)}[ \t]*$\n(.*?)(?=^## |\Z)", visible, re.M | re.S
    )
    if match is None:
        return None
    return markdown[match.start(1):match.end(1)].strip()


def _plain(text: str) -> str:
    return re.sub(r"\s+", " ", text.replace("`", "").replace("\\", "")).strip()


def heading_slug(text: str) -> str:
    plain = re.sub(
        r"\s+", " ", html.unescape(text).replace("`", "").replace("\\", "")
    ).strip()
    slug = re.sub(r"[^a-z0-9]+", "-", plain.lower()).strip("-")
    return slug or "section"


def _heading_slugs(markdown: str) -> list[str]:
    return [
        heading_slug(match.group(2))
        for match in HEADING.finditer(_visible_markdown(markdown))
    ]


def _document_anchors(markdown: str) -> list[str]:
    anchors: list[str] = []
    used: set[str] = set()
    for base in _heading_slugs(markdown):
        anchor = base
        suffix = 1
        while anchor in used:
            anchor = f"{base}-{suffix}"
            suffix += 1
        used.add(anchor)
        anchors.append(anchor)
    return anchors


def _normalise_reference_label(label: str) -> str:
    return " ".join(label.split()).casefold()


def _line_number(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def _definition_destination(destination: str) -> str:
    if destination.startswith("<") and destination.endswith(">"):
        return destination[1:-1]
    return destination


def _reference_definitions(visible: str, source: Path) -> dict[str, str]:
    definitions: dict[str, str] = {}
    for match in REFERENCE_DEFINITION.finditer(visible):
        label = _normalise_reference_label(match.group(1))
        _require(
            label not in definitions,
            f"{source}: duplicate link reference definition [{label}]",
        )
        destination = _definition_destination(match.group(2))
        _require(
            bool(destination.strip()),
            f"{source}:{_line_number(visible, match.start())}: "
            f"link reference definition [{label}] has an empty destination",
        )
        definitions[label] = destination
    return definitions


def _check_fragment(source: Path, fragment: str, document: Path) -> None:
    anchors = set(_document_anchors(_read(document)))
    _require(
        fragment in anchors,
        f"{source}: link fragment #{fragment} does not exist in {document}",
    )


@lru_cache(maxsize=None)
def _current_branch(repository: str) -> str | None:
    try:
        result = subprocess.run(
            ["git", "-C", repository, "symbolic-ref", "--quiet", "--short", "HEAD"],
            capture_output=True,
            text=True,
            check=False,
        )
    except OSError:
        return None
    branch = result.stdout.strip()
    return branch if result.returncode == 0 and branch else None


def _documentation_revisions(repo_root: Path) -> frozenset[str]:
    revisions = {PINNED_DOCUMENTATION_REVISION}
    branch = _current_branch(str(repo_root.resolve()))
    if branch is not None:
        revisions.add(branch)
    return frozenset(revisions)


def _repository_link_skip_reason(
    link: re.Match[str], repo_root: Path
) -> str | None:
    if (
        link.group("owner").lower() != GITHUB_REPOSITORY_OWNER
        or link.group("repository").lower() != GITHUB_REPOSITORY_NAME
    ):
        return GITHUB_LINK_SKIPPED_EXTERNAL
    if link.group("revision") not in _documentation_revisions(repo_root):
        return GITHUB_LINK_SKIPPED_REVISION
    return None


def _repository_fragment_skip_reason(
    link: re.Match[str], document: Path
) -> str | None:
    if link.group("fragment") is None:
        return None
    if link.group("kind") == "tree":
        return GITHUB_LINK_SKIPPED_TREE_FRAGMENT
    if document.suffix != ".md":
        return GITHUB_LINK_SKIPPED_NON_MARKDOWN_FRAGMENT
    return None


def _check_repository_link(
    link: re.Match[str], source: Path, repo_root: Path, target: str
) -> None:
    if _repository_link_skip_reason(link, repo_root) is not None:
        return
    resolved = _require_repository_file(
        repo_root / link.group("path"), source, repo_root, target
    )
    _require(
        link.group("kind") != "blob" or resolved.is_file(),
        f"{source}: link target is not a file: {target!r}",
    )
    if _repository_fragment_skip_reason(link, resolved) is not None:
        return
    fragment = link.group("fragment")
    if fragment:
        _check_fragment(source, fragment, resolved)


def _require_repository_file(
    candidate: Path, source: Path, repo_root: Path, target: str
) -> Path:
    resolved = candidate.resolve()
    root = repo_root.resolve()
    _require(
        resolved == root or root in resolved.parents,
        f"{source}: link escapes the repository: {target!r}",
    )
    _require(resolved.exists(), f"{source}: link target does not exist: {target!r}")
    return resolved


def _check_link_target(
    target: str, source: Path, repo_root: Path, line: int | None = None
) -> None:
    target = _definition_destination(target)
    if not target.strip():
        location = f"{source}:{line}" if line is not None else str(source)
        raise DocsValidationError(f"{location}: link destination is empty")
    if target.startswith(("http://", "https://")):
        repository = GITHUB_REPOSITORY_LINK.fullmatch(target)
        if repository is not None:
            _check_repository_link(repository, source, repo_root, target)
        return
    if target.startswith(("mailto:", "tel:")):
        return
    _require(not target.startswith("//"), f"{source}: unsafe link {target!r}")
    path, separator, fragment = target.partition("#")
    path = path.split("?", 1)[0]
    if not path:
        if separator and fragment:
            _check_fragment(source, fragment, source)
        return
    candidate = (
        repo_root / path.lstrip("/") if path.startswith("/") else source.parent / path
    )
    resolved = _require_repository_file(candidate, source, repo_root, target)
    if fragment and resolved.is_file() and resolved.suffix == ".md":
        _check_fragment(source, fragment, resolved)


def _check_reference_links(
    visible: str,
    definitions: dict[str, str],
    source: Path,
    repo_root: Path,
) -> set[str]:
    used: set[str] = set()
    for match in REFERENCE_LINK.finditer(visible):
        text = match.group(2)
        reference = match.group(3)
        explicit = reference is not None
        if not explicit:
            if visible[match.end() : match.end() + 1] in {"(", ":"}:
                continue
            label = text
        else:
            label = reference or text
        normalised = _normalise_reference_label(label)
        if not normalised:
            continue
        if normalised not in definitions:
            _require(
                not explicit,
                f"{source}: link reference [{normalised}] has no definition",
            )
            continue
        used.add(normalised)
        _check_link_target(definitions[normalised], source, repo_root)
    return used


def _check_links(markdown: str, source: Path, repo_root: Path) -> None:
    source = source if source.is_absolute() else repo_root / source
    visible = _blank_code_spans(_visible_markdown(markdown))
    for match in LINK.finditer(visible):
        _check_link_target(
            match.group("destination"),
            source,
            repo_root,
            _line_number(visible, match.start()),
        )
    for match in QUOTED_BLANK_LINK.finditer(visible):
        raise DocsValidationError(
            f"{source}:{_line_number(visible, match.start())}: "
            "link destination is empty"
        )
    definitions = _reference_definitions(visible, source)
    used = _check_reference_links(visible, definitions, source, repo_root)
    unused = sorted(set(definitions) - used)
    if unused:
        raise DocsValidationError(
            f"{source}: unused link reference definition [{unused[0]}]"
        )


HANDLER_STRUCT = re.compile(r"struct ([a-z_0-9]+)\s*:\s*sys::syscall_handler<\s*\1\s*,")


def canonical_handlers(repo_root: Path) -> dict[str, Path]:
    """Map every handler name to the file that defines it.

    The unit is the handler struct, not the file: epoll defines four handlers
    in one source file, while argv.cpp is a shared helper with none.
    """
    handlers: dict[str, Path] = {}
    for path in (repo_root / "kernel/src").glob("*/syscalls/**/*.cpp"):
        for name in HANDLER_STRUCT.findall(path.read_text()):
            _require(name not in handlers, f"duplicate syscall handler: {name}")
            handlers[name] = path
    return handlers


def authored_source_path(name: str, subsystem: str, category: str) -> str:
    suffix = f"{category}/{name}.md" if subsystem == "proc" else f"{name}.md"
    return f"docs/2/{subsystem}/{suffix}"


def expected_proc_category(handler: Path, repo_root: Path) -> str:
    proc_root = repo_root / "kernel/src/proc/syscalls"
    _require(
        handler.resolve().is_relative_to(proc_root.resolve()),
        f"{handler}: proc syscall handler must live under {proc_root}",
    )
    parts = handler.resolve().relative_to(proc_root.resolve()).parts
    category = "core" if len(parts) == 1 else parts[0]
    _require(category in PROC_CATEGORIES, f"{handler}: unexpected proc category {category}")
    return category


def canonical_syscalls(abi_header: Path) -> list[tuple[int, str]]:
    try:
        entries = sorted(
            (value, name.lower())
            for value, name in parse_syscall_table(
                _read(abi_header), source=str(abi_header)
            )
        )
    except EnumParseError as error:
        raise DocsValidationError(str(error)) from error
    expected_ids = list(range(len(entries)))
    actual_ids = [value for value, _ in entries]
    missing = sorted(set(expected_ids) - set(actual_ids))
    extra = sorted(set(actual_ids) - set(expected_ids))
    _require(
        actual_ids == expected_ids,
        f"{abi_header}: expected contiguous syscall IDs 0..{len(entries) - 1}, "
        f"missing {missing}, extra {extra}",
    )
    _require(
        len({name for _, name in entries}) == len(entries),
        f"{abi_header}: duplicate canonical syscall names",
    )
    return entries


def _load_section1(
    repo_root: Path, docs_root: Path, manifest: dict[str, Any]
) -> tuple[dict[str, Any], ...]:
    section = manifest.get("section1")
    _require(isinstance(section, dict), "manifest.section1 must be an object")
    pages = section.get("pages")
    _require(isinstance(pages, list), "manifest.section1.pages must be a list")
    _require(
        len(pages) == len(SECTION1_NAMES),
        "manifest must contain exactly 32 section-1 command pages",
    )

    records: list[dict[str, Any]] = []
    names: set[str] = set()
    slugs: set[str] = set()
    aliases_seen: set[str] = set()
    authored_paths: set[str] = set()
    for index, page in enumerate(pages):
        _require(isinstance(page, dict), f"section1 page {index} must be an object")
        _require(page.get("section") == 1, f"section1 page {index} has a wrong section")
        _require(page.get("kind") == "command", f"section1 page {index} has a wrong kind")

        name = page.get("name")
        _require(name in SECTION1_NAMES, f"unexpected section1 command {name!r}")
        _require(name not in names, f"duplicate section1 name {name}")
        names.add(name)

        slug = page.get("slug")
        _require(slug == SECTION1_SLUGS[name], f"{name}: stable slug changed")
        _require(slug not in slugs, f"duplicate section1 slug {slug}")
        slugs.add(slug)

        alias = SECTION1_ALIASES[name]
        _require(page.get("aliases") == [alias], f"{name}: explicit alias missing")
        _require(alias not in aliases_seen, f"duplicate section1 alias {alias}")
        aliases_seen.add(alias)

        title = f"{name}(1)"
        _require(page.get("title") == title, f"{name}: title must be {title}")

        source_path = page.get("sourcePath")
        expected_source_path = f"docs/1/{name}.md"
        _require(source_path == expected_source_path, f"{name}: sourcePath must be {expected_source_path}")
        _require(source_path not in authored_paths, f"{name}: duplicate sourcePath {source_path}")
        authored_paths.add(source_path)

        source = _safe_relative(page.get("source"), f"{name}.source")
        expected_source = (
            Path("daemond/daemonctl.c")
            if name == "daemonctl"
            else Path("utils/coreutils/src") / f"{name}.c"
        )
        _require(source == expected_source, f"{name}: source must be {expected_source}")
        _require((repo_root / source).is_file(), f"{name}: source does not exist: {source}")

        document = _safe_relative(source_path, f"{name}.markdown")
        _require(document.parts[:2] == ("docs", "1"), f"{name}: sourcePath must live under docs/1")
        markdown = _read(repo_root / document)
        _require(_h1(markdown, name) == title, f"{name}: authored heading must be {title}")
        name_section = _section(markdown, "NAME")
        _require(name_section is not None, f"{name}: authored page has no NAME")
        _require(_plain(name_section).startswith(f"{name} -"), f"{name}: NAME must start with the command")
        _require(_section(markdown, "SYNOPSIS") is not None, f"{name}: authored page has no SYNOPSIS")
        _require(_section(markdown, "DESCRIPTION") is not None, f"{name}: authored page has no DESCRIPTION")
        headings = _heading_slugs(markdown)
        _require(len(headings) == len(set(headings)), f"{name}: duplicate heading anchors")
        _check_links(markdown, document, repo_root)
        records.append(dict(page, path=document.as_posix(), markdown=markdown))

    _require(names == set(SECTION1_NAMES), "section1 names are incomplete")
    _require(
        [record["name"] for record in records] == list(SECTION1_NAMES),
        "section1 pages must follow the canonical command order",
    )
    _require(
        not (docs_root / "1" / "coreutils.md").exists(),
        "the aggregate docs/1/coreutils.md command reference must be removed",
    )
    return tuple(records)


def _load_section2(repo_root: Path, docs_root: Path, manifest: dict[str, Any], abi_header: Path) -> tuple[dict[str, Any], ...]:
    section = manifest.get("section2")
    _require(isinstance(section, dict), "manifest.section2 must be an object")
    pages = section.get("pages")
    _require(isinstance(pages, list), "manifest.section2.pages must be a list")

    canonical = canonical_syscalls(abi_header)
    _require(
        len(pages) == len(canonical),
        f"manifest must contain exactly {len(canonical)} syscall pages, found {len(pages)}",
    )
    expected_names = {syscall_id: name for syscall_id, name in canonical}
    handlers = canonical_handlers(repo_root)
    records: list[dict[str, Any]] = []
    names: set[str] = set()
    slugs: set[str] = set()
    authored_paths: set[str] = set()
    for index, page in enumerate(pages):
        _require(isinstance(page, dict), f"section2 page {index} must be an object")
        syscall_id = page.get("id")
        _require(
            isinstance(syscall_id, int) and not isinstance(syscall_id, bool),
            f"section2 page {index} has no integer id",
        )
        _require(syscall_id in expected_names, f"unexpected syscall id {syscall_id}")
        name = page.get("name")
        _require(name == expected_names[syscall_id], f"syscall {syscall_id} must be named {expected_names[syscall_id]}")
        _require(name not in names, f"duplicate syscall name {name}")
        names.add(name)

        slug = page.get("slug")
        expected_slug = f"syscall-{syscall_id}-{name.replace('_', '-')}"
        _require(slug == expected_slug, f"{name}: slug must be {expected_slug}")
        _require(slug not in slugs, f"duplicate syscall slug {slug}")
        slugs.add(slug)

        _require(page.get("title") == f"{name}(2)", f"{name}: title must be {name}(2)")
        subsystem = page.get("subsystem")
        _require(subsystem in SECTION2_SUBSYSTEMS, f"{name}: invalid subsystem")
        category = page.get("category")
        _require(isinstance(category, str) and bool(CATEGORY.fullmatch(category)), f"{name}: invalid category")
        handler = handlers.get(name)
        _require(handler is not None, f"{name}: no canonical syscall handler")
        assert handler is not None
        if subsystem == "proc":
            _require(category == expected_proc_category(handler, repo_root), f"{name}: proc category does not match its handler")
        elif subsystem == "dl":
            _require(category == "dl", f"{name}: dl category must be dl")
            _require(
                handler.resolve().is_relative_to((repo_root / "kernel/src/dl/syscalls").resolve()),
                f"{handler}: dl syscall handler must live under kernel/src/dl/syscalls",
            )
        elif subsystem == "fs":
            _require(category == "fs", f"{name}: fs category must be fs")
            _require(
                handler.resolve().is_relative_to((repo_root / "kernel/src/fs/syscalls").resolve()),
                f"{handler}: fs syscall handler must live under kernel/src/fs/syscalls",
            )
        elif subsystem == "mod":
            _require(category == "mod", f"{name}: mod category must be mod")
            _require(
                handler.resolve().is_relative_to((repo_root / "kernel/src/mod/syscalls").resolve()),
                f"{handler}: mod syscall handler must live under kernel/src/mod/syscalls",
            )
        else:
            _require(category == "abi", f"{name}: abi category must be abi")

        source_path = page.get("sourcePath")
        _require(isinstance(source_path, str) and bool(source_path), f"{name}: sourcePath is missing")
        expected_source_path = authored_source_path(name, subsystem, category)
        _require(source_path == expected_source_path, f"{name}: sourcePath must be {expected_source_path}")
        _require(source_path not in authored_paths, f"{name}: duplicate sourcePath {source_path}")
        authored_paths.add(source_path)

        source = _safe_relative(page.get("source"), f"{name}.source")
        _require((repo_root / source).is_file(), f"{name}: source does not exist: {source}")

        kind = page.get("synopsisKind")
        _require(kind in {"public", "raw"}, f"{name}: invalid synopsis kind")
        _require(
            (name == "sigreturn") == (kind == "raw"),
            "sigreturn is the only raw syscall page",
        )

        document = _safe_relative(source_path, f"{name}.markdown")
        _require(document.parts[:2] == ("docs", "2"), f"{name}: sourcePath must live under docs/2")
        markdown = _read(repo_root / document)
        _require(_h1(markdown, name) == f"{name}(2)", f"{name}: authored heading must be {name}(2)")
        synopsis = _section(markdown, "SYNOPSIS")
        _require(synopsis is not None, f"{name}: authored page has no SYNOPSIS")
        declared = page.get("synopsis")
        _require(isinstance(declared, str) and bool(declared), f"{name}: manifest synopsis is missing")
        if kind == "raw":
            _require(declared == RAW_SYNOPSIS, f"{name}: raw synopsis must be the raw ABI notice")
            _require(synopsis == RAW_SYNOPSIS, f"{name}: authored raw synopsis does not match")
        else:
            block = _fenced_block(synopsis)
            _require(block is not None, f"{name}: public synopsis must be one c block")
            _require(block[0] == "c", f"{name}: public synopsis must be one c block")
            _require(block[1].strip() == declared, f"{name}: authored and declared synopsis differ")
        _require(_section(markdown, "DESCRIPTION") is not None, f"{name}: authored page has no DESCRIPTION")
        _check_links(markdown, document, repo_root)
        records.append(dict(page, path=document.as_posix(), markdown=markdown))

    _require(names == set(expected_names.values()), "section2 names do not match the ABI")
    expected_documents = {(repo_root / source_path).resolve() for source_path in authored_paths}
    _require(
        expected_documents == {path.resolve() for path in (docs_root / "2").rglob("*.md")},
        "docs/2 must contain exactly one Markdown page per canonical syscall",
    )
    _require(
        not list((docs_root / "2").glob("*.md")),
        "docs/2 must not contain flat Markdown pages",
    )
    records.sort(key=lambda record: record["id"])
    _require(
        [record["id"] for record in records] == [syscall_id for syscall_id, _ in canonical],
        "section2 pages must follow the canonical ABI order",
    )
    return tuple(records)


def _load_section7(repo_root: Path, docs_root: Path, manifest: dict[str, Any], section2_slugs: set[str]) -> tuple[dict[str, Any], ...]:
    section = manifest.get("section7")
    _require(isinstance(section, dict), "manifest.section7 must be an object")
    pages = section.get("pages")
    _require(isinstance(pages, list), "manifest.section7.pages must be a list")
    _require(
        len(pages) == len(SECTION7_NAMES),
        f"manifest must contain exactly {len(SECTION7_NAMES)} overview pages",
    )

    records: list[dict[str, Any]] = []
    names: set[str] = set()
    slugs = set(section2_slugs)
    for page in pages:
        _require(isinstance(page, dict), "section7 page must be an object")
        name = page.get("name")
        _require(name in SECTION7_NAMES, f"unexpected section7 name {name!r}")
        _require(name not in names, f"duplicate section7 name {name}")
        names.add(name)
        _require(page.get("section") == 7, f"{name}: section must be 7")
        _require(page.get("kind") == "overview", f"{name}: kind must be overview")
        _require(page.get("slug") == SECTION7_SLUGS[name], f"{name}: stable slug changed")
        _require(page.get("slug") not in slugs, f"{name}: duplicate route slug")
        slugs.add(page["slug"])
        aliases = page.get("aliases")
        expected_aliases = list(SECTION7_ALIASES[name])
        _require(
            isinstance(aliases, list) and aliases == expected_aliases,
            f"{name}: aliases must be {expected_aliases}",
        )
        for alias in aliases:
            _require(alias not in slugs, f"{name}: duplicate route alias {alias}")
            slugs.add(alias)
        _require(page.get("title") == f"{name}(7)", f"{name}: title must be {name}(7)")
        source = _safe_relative(page.get("sourcePath"), f"{name}.sourcePath")
        expected_source = (docs_root / "7" / f"{name}.md").relative_to(repo_root)
        _require(source == expected_source, f"{name}: sourcePath must be {expected_source}")
        markdown = _read(repo_root / source)
        _require(_plain(_h1(markdown, name)) == f"{name}(7)", f"{name}: heading must be {name}(7)")
        headings = _heading_slugs(markdown)
        _require(len(headings) == len(set(headings)), f"{name}: duplicate heading anchors")
        _check_links(markdown, source, repo_root)
        records.append(dict(page, path=source.as_posix(), markdown=markdown))
    _require(names == set(SECTION7_NAMES), "section7 names are incomplete")
    _require(
        {(docs_root / "7" / f"{name}.md").resolve() for name in names}
        == {path.resolve() for path in (docs_root / "7").glob("*.md")},
        f"docs/7 must contain exactly the {len(SECTION7_NAMES)} overview pages",
    )
    return tuple(records)


def load_authored_docs(repo_root: Path, docs_root: Path | None = None) -> AuthoredDocs:
    repo_root = repo_root.resolve()
    docs_root = (docs_root or repo_root / "docs").resolve()
    manifest_path = docs_root / "manifest.json"
    _require(manifest_path.is_file(), f"missing documentation manifest: {manifest_path}")
    try:
        manifest = json.loads(manifest_path.read_text())
    except (json.JSONDecodeError, UnicodeDecodeError) as error:
        raise DocsValidationError(f"invalid documentation manifest: {error}") from error
    _require(isinstance(manifest, dict), "documentation manifest must be an object")
    _require("content" not in json.dumps(manifest), "manifest must not contain Markdown bodies")

    section1 = _load_section1(repo_root, docs_root, manifest)
    section2 = _load_section2(
        repo_root,
        docs_root,
        manifest,
        repo_root / "kernel/include/astia/api/syscalls.h",
    )
    reserved_slugs: set[str] = set()
    for record in (*section1, *section2):
        reserved_slugs.add(record["slug"])
        reserved_slugs.update(record.get("aliases", []))
    section7 = _load_section7(repo_root, docs_root, manifest, reserved_slugs)
    return AuthoredDocs(section1=section1, section2=section2, section7=section7)

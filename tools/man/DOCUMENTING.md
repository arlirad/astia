# Astia command, syscall, libc, and overview documentation

This file is the documentation contract for native userspace command
(section 1), syscall (section 2), native libc filesystem/descriptor
(section 3), and subsystem overview (section 7) man pages.

## Ownership and layout

Syscall implementations remain owned by their subsystem. The accepted
section-2 subsystem names and proc categories are defined by
`SECTION2_SUBSYSTEMS` and `PROC_CATEGORIES` in `tools/man/docs_manifest.py`:

```text
kernel/src/proc/syscalls/<name>.cpp              proc core handler
kernel/src/proc/syscalls/<category>/<name>.cpp   proc category handler
kernel/src/fs/syscalls/<name>.cpp                fs handler
kernel/src/dl/syscalls/<name>.cpp                dl handler
kernel/src/mod/syscalls/<name>.cpp               mod handler
kernel/src/sys/syscalls/<name>.cpp               sys handler
```

A `proc` page records the handler under `kernel/src/proc/syscalls` and its
category must match the handler's directory, with `core` for a handler
directly in `syscalls`. An `abi` page records
`kernel/include/astia/api/syscalls.h` as its source.

Handler comments are no longer documentation sources. Do not add `///`
man-page blocks to syscall handlers. The authored documentation is:

```text
docs/1/<name>.md             32 coreutils command pages
docs/1/mod{open,ls,close,stat}.md
                             four module-management pages, outside the section-1 manifest
docs/1/netctl.md             network-control page, outside the section-1 manifest
docs/2/proc/<category>/<canonical>.md
                             proc pages, one directory per category
docs/2/abi/<canonical>.md    public ABI pages
docs/2/dl/<canonical>.md     dynamic-loader pages
docs/2/fs/<canonical>.md     filesystem pages
docs/2/mod/<canonical>.md    module-management pages
docs/7/<name>.md             twenty-two subsystem overviews
docs/manifest.json           section 1 command metadata and section 2/7 documentation metadata
```

The authored section 2 set is 99 pages, IDs 0..98: 98 public pages plus the
raw `sigreturn` page.

The manifest preserves canonical names, numeric IDs, subsystems, categories,
authored source paths, stable route slugs, synopsis text, and `public`/`raw`
kind. Every page records an explicit authored `sourcePath`; the canonical
handler or public wrapper remains in `source`. Source paths intentionally
repeat where several syscalls share an ABI header or process implementation;
the manifest records those expected duplicates.

The section 1 entries preserve the canonical command order, `command` kind,
`docs-<name>-1` slugs, `docs-1-<name>` aliases, `<name>(1)` titles, authored
`docs/1/<name>.md` paths, and implementation sources: `daemonctl` points at
`daemond/daemonctl.c`, and the remaining commands at
`utils/coreutils/src/<name>.c`. The four `mod*` module-management pages and
`docs/1/netctl.md` stay in `docs/1` without section-1 manifest entries.

Section 1 is authored manifest data and must not be synthesized from the
coreutils sources. The aggregate `docs/1/coreutils.md` reference is removed;
the per-command pages replace it. Section 3 remains a separate,
generator-owned `LIBC_PAGES` inventory and must not be copied into `docs/1`,
`docs/2`, or `docs/7`.

Section 7 overview entries are metadata-only and record `section: 7`,
`kind: "overview"`, a canonical `docs-<name>-7` slug, a `docs-7-<name>` alias,
any legacy design-note aliases, an `<name>(7)` title, and an authored
`docs/7/<name>.md` `sourcePath`. The first seven canonical slugs remain
`docs-aio-7`, `docs-alarm-7`, `docs-exec-7`, `docs-rcu-7`,
`docs-sigtimedwait-7`, `docs-spawnve-7`, and `docs-task-7`. Keep existing
heading anchors stable when editing those pages.

The twenty-two section 7 overviews are the seven original pages plus the
stable technical overviews migrated from the old root design notes:

```text
aio(7) alarm(7) exec(7) rcu(7) sigtimedwait(7) spawnve(7) task(7)
acpi(7) architecture(7) limits(7) ext4(7) initrd(7) input(7) module(7) net(7)
pci(7) semaphore(7) signals(7) strings(7) syscall(7) tty(7) versioning(7)
```

The operational pages `docs/ctest.md`, `docs/sanitizer-ci.md`,
`docs/openssh-port.md`, and `docs/zsh-vga.md` remain outside section 7. They
keep their authored root paths and frontend Design note group. The existing
AArch64 manifest drift in `docs/aarch64-virt-boot.md` is a separate known
issue and must not be folded into this change.

## Required man-page sections

Every authored section 1 page provides these Markdown sections:

````markdown
# name(1)

## NAME

name - short description

## SYNOPSIS

```text
name [OPTIONS] [OPERAND]...
```

## DESCRIPTION

Explain the implemented behavior, including operand forms and exit statuses.

## OPTIONS

- `-h`, `--help`: Print command help.

## OUTPUT

Describe standard output and any terminal-dependent layout.

## EXIT STATUS

- `0`: Success.
- `1`: Operational or I/O failure.
- `2`: Usage error.

## ERRORS

List the diagnostics the command prints and the conditions that produce them.

## NOTES

Known limits and behavior that differs from a full POSIX implementation.
````

`daemonctl` uses a `COMMANDS` section in place of `OPTIONS` because it
documents subcommands. Every section 1 page must start with `<name>(1)` and
provide at least `NAME`, `SYNOPSIS`, and `DESCRIPTION`.

Every authored section 2 page provides these Markdown sections:

````markdown
# name(2)

## SYNOPSIS

```c
long astia_name(...);
```

## DESCRIPTION

Explain what the syscall does and define special values such as 0 or -1.

## RETURN VALUE

Describe the successful result and whether the syscall can block.

## ERRORS

- `-EINVAL`: Explain the exact invalid input that causes this case.
- `-EPERM`: Explain the permission failure.

## NOTES

ABI, blocking, ownership, or implementation-specific behavior.
````

`sigreturn` is the only raw page. Its `SYNOPSIS` is the raw ABI notice rather
than a C declaration. Public pages must keep the manifest synopsis equal to
the code block in the authored page.

## Metadata and parity rules

`docs/manifest.json` contains no Markdown bodies. It is the authority for:

- exact section 1 command names in canonical order, `command` kind,
  `docs-<name>-1` slugs, `docs-1-<name>` aliases, and `<name>(1)` titles;
- authored `docs/1/<name>.md` paths, with `daemonctl` sourced from
  `daemond/daemonctl.c` and the other commands from
  `utils/coreutils/src/<name>.c`;
- exact public IDs `0..85` and canonical names;
- stable slugs of the form `syscall-<id>-<name-with-dashes>`;
- source handler paths, including expected shared paths;
- category and `public`/`raw` synopsis kind;
- the exact synopsis and section 7 metadata: `section: 7`, `kind:
  "overview"`, `<name>(7)` title, `docs/7/<name>.md` source path, canonical
  `docs-<name>-7` slug, `docs-7-<name>` alias, and any legacy design-note
  aliases.

The generator validates every authored page against the manifest and the
public ABI header. It also checks the H1, `SYNOPSIS`, and `DESCRIPTION`
sections, section 1 command names, order, slugs, aliases, titles, sources, and
page sections, section 7 names and aliases, relative links, and heading-anchor
uniqueness. The exported section-2 Markdown must be byte-for-byte identical to
the authored `docs/2` page. Frontend metadata must never contain `content` or
Markdown bodies; section 1 pages carry only their authored Markdown path and
implementation source.

Descriptions are sentences:

- start with an uppercase letter;
- end with exactly one period;
- explain the concrete condition;
- use ordinary ASCII `-`, never an em dash or en dash.

## Link and fragment validation

`docs_manifest.py` validates inline and reference links. An inline link or
image must have a non-empty destination: `[text]()`, `[text](<>)`,
`[text](   )`, a destination that is only whitespace, and the quoted-whitespace
form `[text]("  ")` are rejected with the source file and line. The same rule
applies to images (`![alt]()` is rejected). A reference definition with an
empty destination (`[ref]: <>` or `[ref]:`) is rejected for the same reason.
A destination that contains only a title is not an escape hatch: the quoted
text is treated as a literal destination and fails the target-existence check.

A bare `#` is not an empty destination. It names the top of the current page,
so `[text](#)` is accepted; a fragment-only destination such as `#section`
must still name a heading anchor. Autolinks such as
`<https://example.test>` use a different grammar and are not affected.

Relative links and repository GitHub URLs to this repository share one
fragment check: `_document_anchors()` builds anchors with the same
`heading_slug()` used by `tools/man/generate.py`, and duplicate headings
receive `-1`, `-2`, ... suffixes in document order.

A repository URL is resolved against the working tree when it is a `blob` or
`tree` URL for `github.com/arlirad/astia` and its revision is one of:

- the pinned documentation revision, `main` (the frontend default
  `DocsRepositoryConfig.ref`);
- the branch checked out in the working tree.

For a `blob` URL the repository-relative path must exist and a fragment must
name a heading anchor in that Markdown document. For a `tree` URL the
directory must exist.

The validator cannot resolve a URL outside this repository, or a revision
that is not checked out locally (a release tag, a commit SHA, or another
branch), so those are skipped with an explicit reason in
`docs_manifest.py` (`GITHUB_LINK_SKIPPED_*`) instead of being accepted as
valid. A fragment on a `tree` URL or on a non-Markdown file is also skipped
because those URLs do not address a Markdown heading. A link that names an
unpinned revision is therefore not checked against local content even when
the same path exists in the working tree.

## Generator

Generate the static manual and the frontend metadata:

```bash
python3 tools/man/generate.py kernel/src dist/man7 --docs docs \
  --export-section2 frontend/.cache/syscall-docs
node frontend/scripts/generate-docs.mjs
```

The generator:

- reads authored `docs/1`, `docs/2`, `docs/7`, and `docs/manifest.json`;
- validates section 1, section 2, and section 7 metadata before writing
  anything;
- groups the index by `MAN 1 - COMMANDS`, `MAN 2 - SYSTEM CALLS`,
  `MAN 3 - LIBC APIs`, and `MAN 7 - OVERVIEWS`;
- renders section 1 and section 2 pages from authored Markdown and section 3
  pages from the separate `LIBC_PAGES` inventory;
- emits stable heading IDs on rendered section headings;
- rewrites section 7 `docs/7/<name>.md` links to generated `<name>.7.html`
  pages, and other relative `.md` links to repository GitHub blob URLs, while
  preserving fragments;
- copies the Nodivia-derived theme CSS;
- writes one HTML page per section 1, section 2, and section 7 entry;
- exports section-2 metadata plus verbatim authored Markdown for the frontend.

Section 1, section 2, and overview Markdown use a dependency-free subset: ATX
headings, paragraphs, backtick- or tilde-fenced code blocks, and flat ordered
or unordered lists.
The first level-one heading is the page title. Use `--docs PATH` only for a
directory laid out like `docs` with `1/`, `2/`, `7/`, and `manifest.json`.

## Publication safety

The generator validates that its output directory is lexically inside the
repository root and opens every path component with directory-relative,
no-follow operations. It stages a complete generation in a private sibling
directory, fsyncs the staged files and manifest, then activates the tree with
one Linux `renameat2` operation:

- existing generation: `RENAME_EXCHANGE`
- first generation: `RENAME_NOREPLACE`

The active generation is not modified before activation. If staging or
activation fails, the previous manifest and pages remain active. A final
active-tree snapshot is checked immediately before activation. Any entry
added or changed after staging aborts before the directory exchange. Hash
open/read failures and entries that change type during hashing or copying
fail closed without blocking or activating. A remaining OS-level race between
the last snapshot and `renameat2` cannot be
removed without a cooperative lock; if it occurs, the retired tree is
retained as an `.astia-retired-<id>` sibling rather than deleted, preserving
unexpected files for recovery.

The retired generation is removed only after activation succeeds and its
post-exchange snapshot still matches the snapshot taken before staging.
Cleanup errors are deferred and do not turn a successful activation into a
failure. Cooperating generators should run one at a time. Staging directories
are created mode `0700`, opened and pinned immediately, and marked owned only
after the opened FD identity matches the directory entry. Cleanup uses an
atomic quarantine rename plus pinned-FD removal; uncertain identity preserves
the path and reports it. Diagnostics use lexical absolute paths and never
resolve symlinks. Staging collisions are never removed; if allocation fails
after a collision, the pre-existing paths are reported and left untouched.

Regular files are copied with owner, group, mode, ACLs, and extended
attributes preserved. Recreated directories, FIFOs, and the staging root
preserve owner, group, mode, and extended attributes, including POSIX ACLs.
Destination-inherited ACLs and xattrs are cleared before source metadata is
applied. The transaction fails closed if
metadata cannot be read or applied.

Metadata copying depends on `/proc/self/fd`. If procfs is unavailable, the
transaction fails closed before activation. Symlink metadata is not cloned.
Post-exchange verification, retired-name allocation, rename, or cleanup
failures after activation emit a RuntimeWarning with the actual retained path
(retired or existing staging) and the original cause or causes, falling back
to stderr when warnings are configured as errors; the activation itself
remains successful.

The man7 tree and the section-2 export tree are separate per-tree
transactions, not one invocation-wide atomic transaction. The frontend reads
the section-2 export only after the generator process exits successfully.

`renameat2` directory exchange requires Linux and a filesystem that supports
it for sibling directories on the same filesystem, such as ext4, XFS, Btrfs,
or tmpfs. The output directory, including its staging sibling, must remain
inside the repository root.


The index must never mix section 1, section 2, and section 3 links in a
top-level manual section or subsystem group. Every section 1 command page
links as `<name>.1.html` and is titled `<name>(1)`. Every section 2 page links
as `<name>.2.html` and is titled `<name>(2)`; every section 3 page links as
`<name>.3.html` and is titled `<name>(3)`. Every section 7 overview links as
`<name>.7.html` and is titled `<name>(7)`. Pages with the same name in
different sections are distinct pages and must both remain present.

New syscall-specific documentation takes precedence over fallback metadata.
The section 3 API metadata is intentionally maintained against the public
headers under `libc/include` (`fcntl.h`, `unistd.h`, `poll.h`, `sys/select.h`,
`sys/stat.h`, and `sys/wait.h`), the kernel C++ API header
`kernel/include/astia/fs.hpp`, and the native wrappers under `libc/src`
(`sys/unistd.c`, `fs/stat.c`, `aio/*.c`, `io/*.c`, `process/*.c`, and
`time/*.c`); it must not imply POSIX behavior that the current native
implementation does not provide.

## Visual style

The generated pages use the local Nodivia-derived theme in:

```text
tools/man/nodivia.css
```

Keep the man-page structure semantic. Use headings for sections, `<pre>` for
synopses, and nested lists for error explanations. Do not encode section
content as one large paragraph when it is naturally a list.

## Deployment

The deploy target is `arlia` in the deployment repository. Its build command
must generate from `kernel/src`, not only `kernel/src/proc`, so handlers in
every subsystem directory are discovered.

The deployed static root is:

```text
/srv/nodivia/arlia/current
```

The Arbiter site configuration is:

```text
/etc/arbiter/sites/arlia.yaml
```

After changing documentation, verify:

```bash
python3 tools/man/generate.py kernel/src dist/man7 --docs docs
grep -R "<h2>" dist/man7/index.html
find dist/man7 -name '*.7.html' -print
test "$(find dist/man7 -maxdepth 1 -name '*.7.html' | wc -l)" -eq 22
curl -fsS https://arlia.nodivia.pl/kill.html
```

## Coverage contract

The authored section 1 set covers all 32 coreutils indexed by
`docs/1/README.md`, and every page has a matching source: `daemonctl` under
`daemond/`, the rest under `utils/coreutils/src/`. The aggregate
`docs/1/coreutils.md` reference is not restored; new command documentation goes
to `docs/1/<name>.md` and a `section1.pages` manifest entry. The four
module-management pages (`modopen`, `modls`, `modclose`, `modstat`) and
`netctl` remain in `docs/1` with their existing content.

The authored section 2 set includes every direct syscall exported by
`kernel/include/astia/api/syscalls.h`. A syscall must have specific synopsis,
return, error, and state semantics; a generic fallback description is not
acceptable for a newly exported call.

The generated section 3 set covers the native wrappers declared by
`libc/include/unistd.h` and `libc/include/sys/stat.h` where their behavior is
implemented in `libc/src`.  This includes `access`, `getgroups`, `setgroups`,
`chown`, `lchown`, `fchown`, the typed `file_mode` and `file_permissions`
kernel APIs, controlling-terminal process-group wrappers, and the `/dev`
devfs pseudo-device surface.  Pages must describe Astia behavior, including
intentional restrictions, rather than importing a generic POSIX contract.

Use the ASCII hyphen for prose and ABI errno spellings. Do not use em dashes,
en dashes, or non-breaking hyphens in authored documentation.

The current overview pages are:

```text
docs/7/aio.md
docs/7/alarm.md
docs/7/exec.md
docs/7/rcu.md
docs/7/sigtimedwait.md
docs/7/spawnve.md
docs/7/task.md
docs/7/acpi.md
docs/7/architecture.md
docs/7/limits.md
docs/7/ext4.md
docs/7/initrd.md
docs/7/input.md
docs/7/module.md
docs/7/net.md
docs/7/pci.md
docs/7/semaphore.md
docs/7/signals.md
docs/7/strings.md
docs/7/syscall.md
docs/7/tty.md
docs/7/versioning.md
```

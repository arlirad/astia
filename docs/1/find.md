# find(1)

## NAME

find - search a directory tree for files

## SYNOPSIS

```text
find [-H] [-L] [-P] [PATH...] [EXPRESSION]
find --help
find --version
```

## DESCRIPTION

Walk each PATH and its descendants and evaluate EXPRESSION for every entry.
With no PATH, the current directory `.` is used.

The expression is built from tests, actions and operators:

- `!` or `-not`: negation.
- `-a` or `-and`, and the implicit adjacency: conjunction.
- `-o` or `-or`: disjunction.
- `( ... )`: grouping.

`-not` binds tighter than `-a`, which binds tighter than `-o`. When the
expression has no action, `-print` is appended.

Traversal does not follow symbolic links by default. `-H` follows symbolic
links named on the command line, and `-L` follows all of them (detecting
filesystem loops).

## TESTS

- `-name PATTERN`, `-iname PATTERN`: the base name matches the glob
  (case-insensitively for `-iname`).
- `-path PATTERN`, `-ipath PATTERN`: the whole path matches.
- `-type [bcdpfls]`: block, character, directory, fifo, regular file,
  symbolic link or socket.
- `-size N[cwbkMG]`: uses rounded-up N units (default 512-byte blocks; `c`
  bytes, `w` 2, `b` 512, `k` 1024, `M`/`G` powers of 1024). `+N` and `-N`
  select more or less than N.
- `-mtime N`, `-mmin N`: modification age in 24-hour periods or minutes,
  with `+N`/`-N`.
- `-newer FILE`: modified more recently than FILE.
- `-samefile FILE`: the same inode as FILE.
- `-empty`: an empty regular file or directory.
- `-perm [-]MODE`, `-perm /MODE`: exact, all or any of MODE's bits (MODE is
  octal or symbolic, with base 0 for the symbolic form).
- `-user NAME`, `-group NAME`: numeric or account-name identifiers.
- `-inum N`, `-links N`: inode number and link count, with `+N`/`-N`.
- `-readable`, `-writable`, `-executable`: access checks.
- `-true`, `-false`.

## ACTIONS

- `-print`: print the path and a newline (the default action).
- `-print0`: print the path and a NUL.
- `-exec COMMAND ;`: run COMMAND, replacing `{}` with the path; the test is
  true when it exits 0.
- `-delete`: remove the entry (implies `-depth`).
- `-prune`: do not descend into the current directory.
- `-quit`: stop immediately.

## GLOBAL OPTIONS

- `-maxdepth N`, `-mindepth N`: limit the depths that are descended or
  evaluated.
- `-depth`: process a directory after its contents.
- `-xdev` or `-mount`: stay on the starting filesystem.
- `-H`, `-L`, `-P`: symbolic-link handling (see above).
- `--help`, `--version`.

## OUTPUT

One path per line (or NUL) for each entry the expression accepts.

## EXIT STATUS

- `0`: Every path was traversed and every action succeeded.
- `1`: An operand could not be inspected, read or removed, or a loop was
  detected.

## ERRORS

Diagnostics are written to standard error, prefixed with `find: `. A loop
under `-L` prints `find: filesystem loop detected`. Processing continues
where possible.

## NOTES

`-printf`, `-fstype` and the `-ok` family are not implemented.

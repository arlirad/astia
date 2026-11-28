# find(1)

## NAME

find - print a path and its descendants

## SYNOPSIS

```text
find [-H] [-L] [-P] [PATH...]
find --help
find --version
```

## DESCRIPTION

Print each PATH followed by every descendant directory entry. A directory is
printed before its contents. The traversal order within a directory is the
order returned by the directory interface and is not sorted.

With no PATH, the current directory `.` is used. Traversal does not follow
symbolic links by default. `-H` follows symbolic links named on the command
line. `-L` follows all symbolic links and detects filesystem loops.

## OPTIONS

- `-H`: Follow command-line symbolic links.
- `-L`: Follow all symbolic links.
- `-P`: Never follow symbolic links. This is the default.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

One path per line, in pre-order traversal order.

## EXIT STATUS

- `0`: Every path was traversed.
- `1`: A path could not be inspected or read, or a loop was detected.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`find: unknown option`. A loop under `-L` prints
`find: filesystem loop detected: PATH`. Processing continues where possible.

## NOTES

The command has no predicate or action language. It does not support
`-name`, `-type`, `-exec`, or deletion options.

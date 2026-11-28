# rm(1)

## NAME

rm - remove files and directory trees

## SYNOPSIS

```text
rm [-f] [-r] FILE...
rm --help
rm --version
```

## DESCRIPTION

Remove each FILE. A directory requires `-r` or `-R`; without a recursive
option a directory is rejected. With a recursive option, the directory is
emptied and removed.

Recursive removal opens directories with no-follow semantics and checks the
identity of each directory before removing it. Symbolic links are never
traversed. A changed directory identity aborts removal with a loop error.

The resolved filesystem root and the operands `.` and `..` are always
refused.

`-f` suppresses errors for paths that no longer exist. With `-f` and no
operands, the command succeeds.

## OPTIONS

- `-f`, `--force`: Ignore missing paths and allow an empty operand list.
- `-r`, `--recursive`, `-R`: Remove directory trees recursively.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

No output is produced on success.

## EXIT STATUS

- `0`: Every requested path was removed or was absent under `-f`.
- `1`: At least one path could not be removed.
- `2`: No operand was supplied without `-f`.

## ERRORS

Diagnostics are written to standard error. Unknown options print
`rm: unknown option`. The root, `.`, and `..` protections print explicit
refusals. Filesystem failures use the system error text. Processing continues
with later operands.

## NOTES

The command does not support interactive prompts, verbose output, or
directory-only removal. Recursive removal is resistant to symbolic-link
races but is not a general transaction.

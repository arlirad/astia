# touch(1)

## NAME

touch - create files or update timestamps

## SYNOPSIS

```text
touch [-acm] FILE...
touch --help
touch --version
```

## DESCRIPTION

For each FILE, create it if it does not exist or update its timestamps.
Missing files are created with mode `0666` filtered by the process umask.

By default, both access and modification times are set to the current time.
`-a` selects only the access time, and `-m` selects only the modification
time. If both are requested, the command uses the native `utime` path; the
single-field forms use `utimensat` with `UTIME_NOW`. If the native interface
rejects `UTIME_NOW`, the command reads the current time and retries with
explicit timestamps.

`-c` prevents creation. If a FILE is missing and `-c` is present, that
operand is skipped.

## OPTIONS

- `-c`, `--no-create`: Do not create missing files.
- `-a`, `--access`: Update only the access time.
- `-m`, `--modify`: Update only the modification time.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

No output is produced on success.

## EXIT STATUS

- `0`: Every operand was created or updated.
- `1`: A file could not be inspected, created, or updated.
- `2`: No FILE operand was supplied.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`touch: unknown option`. Filesystem failures use the system error text.

## NOTES

The command does not support explicit timestamps or reference files. The
`-a` and `-m` options select the supported native timestamp fields; they do
not fake unsupported timestamp behavior.

# chmod(1)

## NAME

chmod - change file mode bits

## SYNOPSIS

```text
chmod [OPTION]... MODE FILE...
chmod [OPTION]... --reference=RFILE FILE...
chmod --help
chmod --version
```

## DESCRIPTION

Change the mode of each FILE to MODE. MODE is an octal number or a
symbolic mode: `[ugoa]*([-+=]([rwxXst]*|[ugo]))+`, comma-separated.

With `-R`, change directory trees recursively. Symbolic links found in the
tree are left alone; the walk opens each directory with no-follow
semantics.

With `--reference=RFILE`, use RFILE's mode instead of a MODE operand.

## OPTIONS

- `-c`, `--changes`: Like `-v` but report only when a change is made.
- `-f`, `--silent`, `--quiet`: Suppress most error messages. The exit status
  still reports the failure.
- `-v`, `--verbose`: Print a diagnostic for every file processed.
- `-R`, `--recursive`: Change files and directories recursively.
- `--reference=RFILE`: Use RFILE's mode instead of MODE values.
- `--preserve-root`: Do not traverse `/` with `-R` (the default).
- `--no-preserve-root`: Do not treat `/` specially.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

Clustered short options such as `-Rv` are accepted.

## OUTPUT

With `-c` or `-v`:

```text
mode of 'FILE' changed from 0644 (rw-r--r--) to 0600 (rw-------)
mode of 'FILE' retained as 0644 (rw-r--r--)
```

The second line appears only with `-v`.

## EXIT STATUS

- `0`: Every mode was applied.
- `1`: A mode was invalid, a file was inaccessible, or a change failed.

## NOTES

The `X` permission applies to directories and to files that already have an
execute bit. Without an explicit `who`, the umask restricts the affected
bits.

# head(1)

## NAME

head - print the first lines of files

## SYNOPSIS

```text
head [-n NUMBER] [-qv] [FILE]...
head --help
head --version
```

## DESCRIPTION

Copy the first NUMBER lines of each FILE to standard output. NUMBER defaults
to 10. With no FILE, read standard input. An operand of `-` also names
standard input.

NUMBER must be a non-negative decimal integer. A value of zero produces no
output. The `-n` value may be attached (`-n5`) or supplied as the next
argument (`-n 5`).

When more than one file is read, a header line names each file before its
content. `-q` suppresses headers, and `-v` always prints them. Headers use the
form `==> name <==` with a blank line between consecutive headers.

## OPTIONS

- `-n NUMBER`: Print NUMBER lines instead of 10.
- `-q`, `--quiet`, `--silent`: Never print file headers.
- `-v`, `--verbose`: Always print file headers.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

The selected leading bytes of each input, including headers when enabled.

## EXIT STATUS

- `0`: Every input was copied.
- `1`: A file could not be opened, read, written, or closed.
- `2`: An option or NUMBER is invalid.

## ERRORS

Diagnostics are written to standard error. Invalid options and counts print
the usage line and return `2`.

## NOTES

The command counts newline bytes. A final line without a newline is included
when it falls within the requested count. Suffixes such as `k` or `m` are not
supported.

# cut(1)

## NAME

cut - select fields from each input line

## SYNOPSIS

```text
cut -f LIST [-d DELIM] [FILE]...
cut --help
cut --version
```

## DESCRIPTION

Write selected delimiter-separated fields from each line of each FILE. With
no FILE, read standard input. An operand of `-` also names standard input.

The default delimiter is a tab. `-d DELIM` selects the first byte of DELIM as
the field delimiter. `-f LIST` is required.

LIST is a comma-separated list of field numbers and ranges. Field numbers run
from 1 through 64. Each item is one of `N`, `N-M`, `N-`, or `-M`; `N-` selects
through field 64 and `-M` selects fields 1 through M. Selected fields are
written in input order and joined with the delimiter.

## OPTIONS

- `-f LIST`: Select fields. This option is required.
- `-d DELIM`: Use the first byte of DELIM as the delimiter.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

One output line is written for every input line, including the final line
when the input has no trailing newline. An empty selection produces an empty
line.

## EXIT STATUS

- `0`: Every input was processed.
- `1`: A file could not be opened, read, or written.
- `2`: The options, LIST, or operand form is invalid.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`cut: unknown option`. Invalid or missing option operands print the usage
line.

## NOTES

The delimiter is a single byte. An empty delimiter argument is rejected. The
command does not support byte or character selection.

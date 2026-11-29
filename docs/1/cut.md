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

The default delimiter is a tab. `-d DELIM` selects the field delimiter: DELIM
is either one byte or one of the escapes `\t`, `\n`, and `\\`. `-f LIST` is
required.

LIST is a comma-separated list of field numbers and ranges. Field numbers are
positive decimal values with no fixed upper limit beyond the largest value the
parser can represent (an `unsigned long`); a value that overflows it is
rejected. Each item is one of `N`, `N-M`, `N-`, or `-M`; `N-` selects through
the end of the line and `-M` selects fields 1 through M. Selected fields are
written in input order and joined with the delimiter.

## OPTIONS

- `-f LIST`: Select fields. This option is required.
- `-d DELIM`: Use DELIM as the delimiter. DELIM is a single byte or one of
  `\t`, `\n`, and `\\`.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

One output line is written for every input line, including the final line
when the input has no trailing newline. An empty selection produces an empty
line.

## EXIT STATUS

- `0`: Every input was processed.
- `1`: The delimiter is invalid, or a file could not be opened, read, or
  written.
- `2`: The options, LIST, or operand form is invalid.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`cut: unknown option`. Invalid or missing option operands print the usage
line. An empty or multi-character delimiter prints
`cut: the delimiter must be a single character`. A field number too large for
the parser prints `cut: field number is too large`.

## NOTES

The delimiter is a single byte; an empty argument, a multi-byte argument other
than the escapes above, and a multibyte UTF-8 character are rejected. NUL
delimiters are not supported. The command does not support byte or character
selection.

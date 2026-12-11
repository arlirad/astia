# cut(1)

## NAME

cut - print selected parts of lines

## SYNOPSIS

```text
cut OPTION... [FILE]...
cut --help
cut --version
```

## DESCRIPTION

Print selected parts of lines from each FILE to standard output. With no
FILE, read standard input; `-` also names standard input.

Exactly one of `-b`, `-c` and `-f` must be given. LIST is a comma-separated
set of ranges: `N`, `N-M`, `N-` (to end of line) and `-M` (from 1).
Positions and fields are numbered from 1. Overlapping ranges are merged.

With `-f`, fields are separated by the delimiter (TAB by default); a line
without the delimiter is printed whole unless `-s`. With `-b`/`-c`, selected
bytes (characters) are printed, and `--output-delimiter` separates the
selected ranges.

In the C locale bytes and characters are the same.

## OPTIONS

- `-b`, `--bytes=LIST`: Select only these bytes.
- `-c`, `--characters=LIST`: Select only these characters.
- `-d`, `--delimiter=DELIM`: Use DELIM instead of TAB for the field
  delimiter. DELIM is exactly one byte; an empty DELIM means the NUL byte.
- `-f`, `--fields=LIST`: Select only these fields; also print any line that
  contains no delimiter character, unless `-s`.
- `-s`, `--only-delimited`: Do not print lines not containing delimiters.
- `--complement`: Complement the set of selected bytes, characters or
  fields.
- `--output-delimiter=STRING`: Use STRING as the output delimiter; the
  default is the input delimiter.
- `-z`, `--zero-terminated`: Line delimiter is NUL, not newline.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## EXIT STATUS

- `0`: Every line was processed.
- `1`: An option, list or delimiter was invalid, or a file could not be
  opened or read.

## ERRORS

Diagnostics are written to standard error, for example
`cut: only one list may be specified`, `cut: fields are numbered from 1`,
`cut: invalid field range`,
`cut: the delimiter must be a single character`,
`cut: an input delimiter makes sense` only `when operating on fields`, and
`cut: you must specify a list of bytes, characters, or fields`.

## NOTES

Unlike previous Astia versions, `-d` does not accept `\t` or `\n` escapes:
the standard tool takes one literal byte.

# cat(1)

## NAME

cat - concatenate files to standard output

## SYNOPSIS

```text
cat [FILE]...
cat --help
cat --version
```

## DESCRIPTION

Copy each FILE to standard output in operand order. With no FILE, copy
standard input. An operand of `-` also names standard input.

Reading continues after a file cannot be opened or read, and the command
returns a failure status if any operand failed.

## OPTIONS

- `--`: End option parsing. A file name beginning with `-` can be read after
  it.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

`--help` and `--version` are recognized as operands until `--` is seen, so a
file literally named `--help` must be named after `--`.

## OUTPUT

The raw bytes of each input are written unchanged. No line or escape
processing is performed.

## EXIT STATUS

- `0`: Every input was copied.
- `1`: At least one file could not be opened, read, written, or closed.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`cat: unknown option`. An open or read failure prints `cat: PATH`. A close
failure prints `cat: PATH: close failed`.

## NOTES

`cat` is binary-safe and does not add or remove newlines.

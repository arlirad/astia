# cat(1)

## NAME

cat - concatenate files to standard output

## SYNOPSIS

```text
cat [OPTION]... [FILE]...
cat --help
cat --version
```

## DESCRIPTION

Copy each FILE to standard output in operand order. With no FILE, copy
standard input. An operand of `-` also names standard input.

Reading continues after a file cannot be opened or read, and the command
returns a failure status if any operand failed.

## OPTIONS

- `-A`, `--show-all`: Equivalent to `-vET`.
- `-b`, `--number-nonblank`: Number nonempty output lines; overrides `-n`.
- `-e`: Equivalent to `-vE`.
- `-E`, `--show-ends`: Display `$` at the end of each line.
- `-n`, `--number`: Number all output lines.
- `-s`, `--squeeze-blank`: Suppress repeated empty output lines.
- `-t`: Equivalent to `-vT`.
- `-T`, `--show-tabs`: Display TAB characters as `^I`.
- `-u`: Ignored.
- `-v`, `--show-nonprinting`: Use `^` and `M-` notation, except for LFD and
  TAB.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

Options may follow operands. `--` ends option parsing, so a file literally
named `--help` must be named after `--`.

## OUTPUT

The input bytes, transformed by the requested options. Line numbers are
printed as a six-column number and a TAB. With `-s`, runs of empty lines
collapse to one.

## EXIT STATUS

- `0`: Every input was copied.
- `1`: At least one file could not be opened, read, written, or closed.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`cat: unknown option`. An open or read failure prints `cat: PATH` followed
by the reason. A close failure prints `cat: PATH: close failed`.

## NOTES

`cat` is binary-safe and does not add or remove newlines. Numbering and the
`^`/`M-` notation continue across file boundaries.

# grep(1)

## NAME

grep - print lines matching a basic regular expression

## SYNOPSIS

```text
grep [-i] [-n] [-v] PATTERN [FILE]...
grep --help
grep --version
```

## DESCRIPTION

Read each FILE and write lines that match PATTERN. With no FILE, read
standard input. An operand of `-` also names standard input. Options are
processed before PATTERN; after PATTERN, every remaining operand is a file
name.

PATTERN is interpreted as a POSIX basic regular expression. Supported
constructs are anchors `^` and `$`, `.`, `*`, bracket expressions, `\`
escaping, `\(` and `\)` groups, `\{m,n\}` intervals, and `\1` through `\9`
back-references. `-i` ignores case, `-n` prefixes matching lines with their
input line number, and `-v` selects non-matching lines.

When more than one file is read, each output line is prefixed with the file
name. A line number, when requested, follows the file prefix. A final line
without a newline is written with a newline.

## OPTIONS

- `-i`: Ignore case.
- `-n`: Prefix each selected line with its line number.
- `-v`: Select non-matching lines.
- `--`: End option parsing before PATTERN.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

Selected input lines, optionally prefixed by file name and line number.

## EXIT STATUS

- `0`: At least one line was selected.
- `1`: No line was selected.
- `2`: A pattern, file, or output error occurred.

## ERRORS

Diagnostics are written to standard error. An invalid expression prints
`grep: invalid regular expression`. A match-limit failure prints
`grep: match limit exceeded`. File and output failures also return `2`.

## NOTES

The regular-expression engine is a bounded native implementation, not a full
POSIX library. A pattern beginning with `-` requires `--` before it.

# grep(1)

## NAME

grep - print lines matching a pattern

## SYNOPSIS

```text
grep [OPTION]... PATTERNS [FILE]...
grep [OPTION]... -e PATTERNS ... [FILE]...
grep [OPTION]... -f FILE ... [FILE]...
grep --help
grep --version
```

## DESCRIPTION

Read each FILE and write lines that match any of the patterns. With no
FILE, read standard input. An operand of `-` also names standard input.

The first non-option operand is the pattern unless `-e` or `-f` supplied
one; later operands are files. An empty pattern matches every line.

Patterns are POSIX basic regular expressions: anchors `^` and `$`, `.`,
`*`, bracket expressions, `\` escaping, `\(` `\)` groups, `\{m,n\}`
intervals and `\1`-`\9` back-references. With `-F` each pattern is a literal
string instead.

When more than one file is read, each output line is prefixed with the file
name (`-H` forces it, `-h` hides it). A line number (`-n`) follows the file
prefix. A final line without a newline is written with one.

## OPTIONS

- `-c`, `--count`: Print a count of selected lines per FILE instead of the
  lines.
- `-e`, `--regexp=PATTERNS`: Use PATTERNS as a pattern; repeatable.
- `-f`, `--file=FILE`: Take patterns from FILE, one per line; `-` means
  standard input. Repeatable.
- `-F`, `--fixed-strings`: Patterns are literal strings.
- `-h`, `--no-filename`: Suppress the file name prefix.
- `-H`, `--with-filename`: Print the file name prefix.
- `-i`, `--ignore-case`: Ignore case.
- `-l`, `--files-with-matches`: Print only the names of files with a match.
- `-L`, `--files-without-match`: Print only the names of files without a
  match.
- `-m`, `--max-count=NUM`: Stop after NUM selected lines per file.
- `-n`, `--line-number`: Prefix each selected line with its line number.
- `-q`, `--quiet`, `--silent`: Suppress all output; stop at the first match.
- `-s`, `--no-messages`: Suppress error messages about unreadable files.
- `-v`, `--invert-match`: Select non-matching lines.
- `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

Note that `-h` is no-filename, as with the standard tool; help is `--help`.

## OUTPUT

Selected input lines, optionally prefixed by file name and line number, or
the file names (`-l`/`-L`) or counts (`-c`).

## EXIT STATUS

- `0`: At least one line was selected.
- `1`: No line was selected.
- `2`: A pattern, file, or output error occurred. With `-q`, a match makes
  the command succeed even after an error.

## ERRORS

Diagnostics are written to standard error. An invalid expression prints
`grep: invalid regular expression`. A match-limit failure prints
`grep: match limit exceeded`. File and output failures also return `2`.

## NOTES

The regular-expression engine is a bounded native implementation, not a full
POSIX library; extended expressions (`-E`) are not supported yet. A pattern
beginning with `-` requires `-e` or `--` before it.

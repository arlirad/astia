# wc(1)

## NAME

wc - print newline, word, and byte counts

## SYNOPSIS

```text
wc [OPTION]... [FILE]...
wc [OPTION]... --files0-from=FILE
wc --help
wc --version
```

## DESCRIPTION

Print newline, word, and byte counts for each FILE, and a total line when
more than one FILE is given. A word is a nonempty sequence of non white
space delimited by white space characters or by start or end of input. With
no FILE, read standard input; `-` also names standard input.

The counts are always printed in this order: newlines, words, characters,
bytes, maximum line length. When no count option is given, newlines, words
and bytes are printed.

In the C locale characters and bytes are the same. The maximum line length
counts TAB to the next multiple of 8, printable bytes as one column, and
other control bytes as zero.

## OPTIONS

- `-c`, `--bytes`: Print the byte counts.
- `-m`, `--chars`: Print the character counts.
- `-l`, `--lines`: Print the newline counts.
- `-L`, `--max-line-length`: Print the maximum line length.
- `-w`, `--words`: Print the word counts.
- `--files0-from=FILE`: Read the file names from FILE, NUL-terminated; `-`
  means standard input. File operands cannot be combined with it.
- `--total=WHEN`: When to print the total line: `auto` (default, only for
  more than one file), `always`, `only` or `never`.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

Each count is right-aligned to a common width, the same one the standard
tool uses: one column when a single count is printed for a single file,
otherwise as wide as the largest count (at least seven columns for
non-regular inputs). The name follows the last count, then a newline.

## EXIT STATUS

- `0`: Every count was printed.
- `1`: A file could not be opened or read, a file name was empty, or writing
  failed.

## NOTES

Only the exact operand `-` selects standard input; a one-character file name
is opened as a file.

# wc(1)

## NAME

wc - print line, word, and byte counts

## SYNOPSIS

```text
wc [-l] [-w] [-c] [FILE]...
wc --help
wc --version
```

## DESCRIPTION

Count newline bytes, words, and bytes for each FILE. With no FILE, read
standard input. An operand of `-` also names standard input.

With no field option, all three counts are printed. Otherwise only the
selected counts are printed. Counts always appear in the order lines, words,
bytes, regardless of option order. A file name follows the counts when a file
operand was read.

When more than one operand is supplied, a final `total` line contains the
sums of the successfully counted inputs. A failed operand still counts toward
the operand total.

Words are runs of non-whitespace bytes. Whitespace is space, tab, newline,
vertical tab, form feed, and carriage return.

## OPTIONS

- `-l`: Print newline counts.
- `-w`: Print word counts.
- `-c`: Print byte counts.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help when it is the sole argument.
- `--version`: Print the Astia coreutils version when it is the sole argument.

Short options may be combined.

## OUTPUT

One line per input, optionally followed by a `total` line.

## EXIT STATUS

- `0`: Every input was counted.
- `1`: A file could not be opened, read, or written, or an option was invalid.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`wc: unknown option`. File failures use the operand name and processing
continues.

## NOTES

The command does not support character counts, maximum line length, or
file-list operands. There is no usage error for an empty operand list because
standard input is the default.

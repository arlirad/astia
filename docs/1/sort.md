# sort(1)

## NAME

sort - sort lines of text

## SYNOPSIS

```text
sort [-r] [-u] [FILE]...
sort --help
sort --version
```

## DESCRIPTION

Read all input lines, sort them, and write the result to standard output.
With no FILE, read standard input. An operand of `-` also names standard
input. Multiple inputs are concatenated before sorting.

Comparison is bytewise in C-locale order. The trailing newline is excluded
from the comparison key but is preserved in the output. `-r` reverses the
comparison order. `-u` removes lines with equal keys after sorting.

All input lines are held in memory before sorting. A file that cannot be
opened or read aborts the command and later files are not processed.

## OPTIONS

- `-r`: Reverse the sort order.
- `-u`: Remove adjacent duplicate keys after sorting.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

The sorted lines. The final line keeps its original trailing-newline state.

## EXIT STATUS

- `0`: The input was sorted and written.
- `1`: A file could not be opened or read, a write failed, or memory was
  exhausted.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`sort: unknown option`. A missing input file prints its name and returns `1`.

## NOTES

The sort is not stable, so equal keys may appear in any order. There are no
field, numeric, locale, or key-selection options. Uniqueness compares the same
newline-stripped keys used for sorting.

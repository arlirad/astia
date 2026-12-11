# seq(1)

## NAME

seq - print a sequence of numbers

## SYNOPSIS

```text
seq [OPTION]... LAST
seq [OPTION]... FIRST LAST
seq [OPTION]... FIRST INCREMENT LAST
seq --help
seq --version
```

## DESCRIPTION

Print numbers from FIRST (default 1) to LAST in INCREMENT steps (default
1). A negative INCREMENT counts down. An INCREMENT of zero is an error.
Nothing is printed when the sequence is empty (for example, when FIRST is
already past LAST).

Operands may be integers or floating-point numbers. With integer operands
the output is integral; otherwise each value is printed with as many
decimals as the operand with the most, so `seq 1 .5 2` prints `1.0` through
`2.0`.

## OPTIONS

- `-f`, `--format=FORMAT`: Use a printf-style FORMAT, which must contain
  exactly one `%` conversion of type `a`, `A`, `e`, `E`, `f`, `g` or `G`.
- `-s`, `--separator=STRING`: Separate numbers with STRING instead of a
  newline.
- `-w`, `--equal-width`: Pad all numbers with leading zeroes to the same
  width.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

`-w` and `-f` may not be combined.

## OUTPUT

One number per separator (newline by default), followed by a final newline.

## EXIT STATUS

- `0`: The sequence was printed (even when empty).
- `1`: An operand was not a number, the increment was zero, or an option
  was invalid.

## NOTES

Options are only recognized before the first operand, so a negative number
such as `-1` is a valid operand in `seq 5 -1 3`.

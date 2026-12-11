# printf(1)

## NAME

printf - format and print data

## SYNOPSIS

```text
printf FORMAT [ARGUMENT]...
printf --help
printf --version
```

## DESCRIPTION

Print ARGUMENT(s) according to FORMAT. FORMAT is reused as often as needed
to consume every ARGUMENT; a format with no conversions is printed once.

Missing arguments are treated as an empty string or zero, without a
diagnostic. A malformed numeric argument prints a diagnostic and makes the
command fail.

## FORMAT

Ordinary text is written unchanged, with these escapes: `\\`, `\a`, `\b`,
`\f`, `\n`, `\r`, `\t`, `\v`, `\0NNN` (octal, one to three digits) and
`\xHH` (one or two hexadecimal digits).

The conversions are `%d`, `%i`, `%u`, `%o`, `%x`, `%X`, `%c`, `%s`, `%b`,
`%q`, `%e`, `%E`, `%f`, `%F`, `%g`, `%G`, `%a`, `%A` and `%%`, with the
usual flags, width, precision and `*` width or precision taken from the
arguments.

- `%b` expands escapes in the argument; `\c` stops all further output.
- `%q` quotes the argument so a shell reads it back as one word.
- `%c` prints the first character of the argument (nothing when empty).

Numeric arguments accept an optional quoted character (`'A`), `0x`
hexadecimal, leading `0` octal and decimal text.

## EXIT STATUS

- `0`: Every argument was formatted.
- `1`: A numeric argument was invalid or writing failed.

## NOTES

The FORMAT operand is required; `printf` with no operands prints a usage
line and fails.

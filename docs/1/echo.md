# echo(1)

## NAME

echo - write arguments to standard output

## SYNOPSIS

```text
echo [-n] [ARG]...
echo --help
echo --version
```

## DESCRIPTION

Write ARG values to standard output separated by single spaces, followed by a
newline. A first argument exactly equal to `-n` suppresses the final newline.

No escape sequences are interpreted. Options other than a leading `-n` are
written as ordinary arguments.

## OPTIONS

- `-n`: Suppress the final newline. Only the first argument is recognized.

`-h`, `--help`, and `--version` are recognized only when they are the sole
argument.

## OUTPUT

The arguments and, unless suppressed, one trailing newline.

## EXIT STATUS

- `0`: The output was written.
- `1`: Writing to standard output failed.

## ERRORS

A write failure is reported through the exit status. There is no usage error
for extra arguments.

## NOTES

The command does not support `-e`, `-E`, backslash escapes, or combined
options.

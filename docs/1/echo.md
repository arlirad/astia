# echo(1)

## NAME

echo - write arguments to standard output

## SYNOPSIS

```text
echo [-neE] [STRING]...
echo --help
echo --version
```

## DESCRIPTION

Write the STRING arguments to standard output separated by single spaces and
followed by a newline. `--help` and `--version` are only recognized when they
are the sole argument.

## OPTIONS

- `-n`: Do not output the trailing newline.
- `-e`: Enable interpretation of backslash escapes.
- `-E`: Disable interpretation of backslash escapes (the default).
- `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

Leading arguments made only of `n`, `e` and `E` are options; anything else,
including `-` and `--`, is echoed literally. The last of `-e` and `-E` wins.

## ESCAPES

With `-e` (or when `POSIXLY_CORRECT` is set), the following sequences are
recognized:

- `\\`, `\a`, `\b`, `\e`, `\f`, `\n`, `\r`, `\t`, `\v`
- `\c`: Produce no further output, including no trailing newline.
- `\0NNN`: The byte with octal value NNN (one to three digits).
- `\xHH`: The byte with hexadecimal value HH (one or two digits).

An unrecognized escape keeps its backslash.

## EXIT STATUS

- `0`: The strings were written.
- `1`: Writing failed.

## NOTES

Use `printf` when arguments may start with `-`.

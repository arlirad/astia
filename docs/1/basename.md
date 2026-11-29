# basename(1)

## NAME

basename - return the final component of a pathname

## SYNOPSIS

```text
basename STRING [SUFFIX]
basename --help
basename --version
```

## DESCRIPTION

Write the final component of STRING to standard output. Trailing slashes are
removed before the final component is selected. An empty STRING produces an
empty line, and a STRING made only of slashes produces `/`.

When SUFFIX is present, it is removed from the final component only when it is
a proper suffix shorter than that component. A SUFFIX equal to the whole
component is not removed.

`--` ends option parsing, so a STRING that begins with `-` can be named after
it.

## OPTIONS

- `--`: End option parsing.

`-h`, `--help`, and `--version` are recognized only when they are the sole
argument.

## OUTPUT

One line containing the selected pathname component.

## EXIT STATUS

- `0`: The component was written.
- `1`: Writing to standard output failed.
- `2`: The operand count is invalid.

## ERRORS

An invalid operand count prints the usage line to standard error and exits
`2`. A write failure is reported only through the exit status.

## NOTES

`basename` performs a string transformation. It does not access the
filesystem and does not resolve symbolic links.

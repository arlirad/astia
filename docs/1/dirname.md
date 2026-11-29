# dirname(1)

## NAME

dirname - return the directory component of a pathname

## SYNOPSIS

```text
dirname STRING
dirname --help
dirname --version
```

## DESCRIPTION

Write the directory portion of STRING to standard output. Trailing slashes
are removed, then the final component and its preceding slashes are removed.

A STRING made only of slashes produces `/`. A STRING with no slash produces
`.`. An empty STRING also produces `.`.

`--` ends option parsing, so a STRING that begins with `-` can be named after
it.

## OPTIONS

- `--`: End option parsing.

`-h`, `--help`, and `--version` are recognized only when they are the sole
argument.

## OUTPUT

One line containing the selected directory component.

## EXIT STATUS

- `0`: The component was written.
- `1`: Writing to standard output failed.
- `2`: The operand count is invalid.

## ERRORS

An invalid operand count prints the usage line to standard error and exits
`2`. A write failure is reported only through the exit status.

## NOTES

`dirname` performs a string transformation. It does not access the
filesystem and does not resolve symbolic links.

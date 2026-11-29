# pwd(1)

## NAME

pwd - print the current working directory

## SYNOPSIS

```text
pwd
pwd --help
pwd --version
```

## DESCRIPTION

Write the current working directory to standard output. The path is read with
`getcwd` into a 256-byte buffer.

## OPTIONS

- `-h`, `--help`: Print the command help when it is the sole argument.
- `--version`: Print the Astia coreutils version when it is the sole argument.

No other options are accepted.

## OUTPUT

One line containing the current working directory.

## EXIT STATUS

- `0`: The directory was printed.
- `1`: The directory could not be read or written.
- `2`: Arguments were supplied.

## ERRORS

Diagnostics are written to standard error. A failed lookup prints
`pwd: cannot read current directory`. Any argument prints the usage line.

## NOTES

The command does not support logical or physical path selection. Paths longer
than the fixed buffer cannot be printed.

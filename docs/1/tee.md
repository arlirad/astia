# tee(1)

## NAME

tee - copy standard input to standard output and files

## SYNOPSIS

```text
tee [-a] [FILE]...
tee --help
tee --version
```

## DESCRIPTION

Copy standard input to standard output and to each FILE. With no FILE, only
standard output is written.

Each FILE is opened for writing with mode `0666` filtered by the process
umask. `-a` opens files for append instead of truncation. At most 32 output
files are accepted.

If a file cannot be opened, the command reports the failure, continues with
the remaining files, and still copies input to the outputs that opened
successfully.

## OPTIONS

- `-a`: Append to files instead of truncating them.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

Standard input is copied unchanged to standard output and every successfully
opened FILE.

## EXIT STATUS

- `0`: Every input chunk was written successfully.
- `1`: An input, output, or file-open operation failed.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`tee: unknown option`. More than 32 file operands print
`tee: too many output files`. File-open failures print the operand name. A
close failure prints `tee: NAME: close failed`.

## NOTES

Output file descriptors are closed when input ends, and a close failure is
folded into the exit status. The command does not support signal-ignoring
options.

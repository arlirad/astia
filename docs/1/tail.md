# tail(1)

## NAME

tail - output the last part of files

## SYNOPSIS

```text
tail [OPTION]... [FILE]...
tail --help
tail --version
```

## DESCRIPTION

Print the last 10 lines of each FILE. With more than one FILE a header
names each one, and `-` names standard input. With no FILE, read standard
input.

By default the last lines are printed; `-n +NUM` and `-c +NUM` start at line
or byte NUM instead. A count is a decimal number with an optional suffix:
`b` (512), `k` or `K` (1024), `M` (1024²) and `G` (1024³). The historical
`-NUM` form is the same as `-n NUM`, and `+NUM` as `-n +NUM`.

## OPTIONS

- `-c [-]NUM`, `--bytes=[-]NUM`: Output the last NUM bytes; with `+NUM`,
  start at byte NUM.
- `-f`, `--follow[=name|descriptor]`: Output appended data as the file
  grows. Only one file (or standard input) is supported.
- `-n [-]NUM`, `--lines=[-]NUM`: Output the last NUM lines; with `+NUM`,
  start at line NUM.
- `-q`, `--quiet`, `--silent`: Never print file name headers.
- `-v`, `--verbose`: Always print file name headers.
- `-z`, `--zero-terminated`: Line delimiter is NUL, not newline.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

The last of `-c` and `-n` wins.

## OUTPUT

The selected tail of each input, in operand order, with `==> FILE <==`
headers when requested. A final line without a newline is written as it is.

## EXIT STATUS

- `0`: Every file was processed.
- `1`: A file could not be opened or read, or writing failed.

## NOTES

`-f` polls the descriptor, so it also works on a regular file that grows.
With no `-f`, reading stops at end of file.

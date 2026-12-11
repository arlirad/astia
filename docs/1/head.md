# head(1)

## NAME

head - print the beginning of files

## SYNOPSIS

```text
head [OPTION]... [FILE]...
head -NUM[-c] [FILE]...
head --help
head --version
```

## DESCRIPTION

Print the first 10 lines of each FILE. With more than one FILE a header
names each one, and `-` names standard input. With no FILE, read standard
input.

A count is a decimal number with an optional suffix: `b` (512), `k` or `K`
(1024), `kB` (1000), `M` (1024²), `MB` (1000²), `G` (1024³) and `GB`
(1000³). A negative count prints all but the last N units.

## OPTIONS

- `-c [-]NUM`, `--bytes=[-]NUM`: Print the first NUM bytes; with `-NUM`,
  print all but the last NUM bytes.
- `-n [-]NUM`, `--lines=[-]NUM`: Print the first NUM lines instead of the
  first 10; with `-NUM`, print all but the last NUM lines.
- `-q`, `--quiet`, `--silent`: Never print file name headers.
- `-v`, `--verbose`: Always print file name headers.
- `-z`, `--zero-terminated`: Line delimiter is NUL, not newline.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

The historical `-NUM` form is the same as `-n NUM`, and `-NUMc` as
`-c NUM`. The last of `-c` and `-n` wins.

## OUTPUT

The selected prefix of each input, in operand order, with
`==> FILE <==` headers when requested. Lines include their terminator; the
last, unterminated line counts as a line.

## EXIT STATUS

- `0`: Every file was copied.
- `1`: A file could not be opened or read, or writing failed.
- `2`: An option or count was invalid.

## NOTES

Reading stops as soon as the requested prefix is complete, so `head` on a
pipe does not consume the rest of the input.

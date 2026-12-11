# xargs(1)

## NAME

xargs - build and run command lines from standard input

## SYNOPSIS

```text
xargs [OPTION]... COMMAND [INITIAL-ARGS]...
xargs --help
xargs --version
```

## DESCRIPTION

Read items from standard input and run COMMAND with INITIAL-ARGS followed by
as many items as fit. COMMAND defaults to `echo`.

By default items are separated by white space, and single quotes, double
quotes and backslash escapes group text into one item. With `-0` or `-d`
each record between delimiters is one item, with no quote handling.

An item equal to `-E`'s end marker stops reading.

## OPTIONS

- `-0`, `--null`: Items are separated by NUL, not white space.
- `-a`, `--arg-file=FILE`: Read items from FILE instead of standard input.
- `-d`, `--delimiter=DELIM`: Items are separated by DELIM (one character;
  `\n`, `\t` and `\0` are understood).
- `-E`, `--eof=EOF`: Set the end-of-input marker (default: none).
- `-I`, `--replace=R`: Replace every R in the initial arguments with the
  item and run one command per item.
- `-L`, `--max-lines=N`: Use at most N items per command.
- `-n`, `--max-args=N`: Use at most N arguments per command line.
- `-P`, `--max-procs=N`: Accepted; commands run one at a time.
- `-r`, `--no-run-if-empty`: Do not run the command when the input is empty.
- `-s`, `--max-chars=N`: Limit the command line to N characters
  (default 131072).
- `-t`, `--verbose`: Print each command before running it.
- `-x`, `--exit`: Exit when the size limit is exceeded.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## EXIT STATUS

- `0`: Every command succeeded.
- `123`: At least one command exited 1 through 125.
- `124`: A command exited 255.
- `125`: A command was killed by a signal.
- `126`: The command could not be run.
- `127`: The command was not found.
- `1`: An option or the input was invalid.

## NOTES

Without `-r`, an empty input still runs COMMAND once (so `xargs` prints one
empty line). The command is looked up through `PATH` with `execvp`, like a
shell would.

# env(1)

## NAME

env - display or modify the process environment

## SYNOPSIS

```text
env [-s] [NAME=VALUE]... [COMMAND [ARG]...]
env --help
env --version
```

## DESCRIPTION

With no COMMAND, write environment entries to standard output. Entries keep
their `environ` order unless `-s` or `--sorted` is used.

Leading `NAME=VALUE` arguments are applied to the environment before a
command is started. Assignment processing stops at the first argument that is
not an assignment. If a COMMAND remains, the command is executed with the
remaining arguments through `execvp`. A successful execution replaces the
current process and does not return.

`-s` and `--sorted` must precede assignments. They sort complete
`NAME=VALUE` entries bytewise with the C-locale string comparison used by
`strcmp`. Sorting never changes the environment and never changes the
environment of a command.

## OPTIONS

- `-s`, `--sorted`: Sort printed environment entries by the whole entry.
- `-h`, `--help`: Print the command help when it is the sole argument.
- `--version`: Print the Astia coreutils version when it is the sole argument.

`--` is not an option terminator for `env`. An argument beginning with `-`
that is not `-s` or `--sorted` is a usage error during assignment processing.

## OUTPUT

When printing the environment, one `NAME=VALUE` entry per line.

## EXIT STATUS

- `0`: The environment was printed.
- `1`: Writing the environment failed.
- `125`: The command line, an assignment, or sorting failed.
- `126`: COMMAND was found but could not be executed.
- `127`: COMMAND was not found.

## ERRORS

Diagnostics are written to standard error. A missing assignment name,
option-like assignment, or allocation failure prints a diagnostic and exits
`125`.

## NOTES

Environment entries are not unset, and the command does not support `-i`,
`-u`, or a `--` separator. Sorting uses the entire `NAME=VALUE` byte string,
so `A=10` sorts before `A=2`, and uppercase letters sort before lowercase
letters.

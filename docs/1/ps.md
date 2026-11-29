# ps(1)

## NAME

ps - print a process snapshot

## SYNOPSIS

```text
ps
```

## DESCRIPTION

Take one point-in-time process snapshot and print one line per visible
process. The snapshot is obtained from the native process snapshot
operation.

The output columns are PID, parent PID, process-group ID, UID, GID, state
letter, controlling terminal, and command name. A process without a
controlling terminal prints `-` in the CTTY column. A process without a
command name prints `?`.

State letters are `F` for fresh, `R` for runnable, `T` for stopping or
stopped, `Z` for zombie, `X` for dead, and `?` for an unknown state.

## OPTIONS

There are no options.

## OUTPUT

A header line followed by one line per process:

```text
PID    PPID   PGID   UID    GID    STAT CTTY       COMMAND
```

## EXIT STATUS

- `0`: The snapshot was printed.
- `1`: The snapshot could not be obtained or output failed.
- `2`: Arguments were supplied.

## ERRORS

Diagnostics are written to standard error. A snapshot failure prints
`ps: process snapshot unavailable`. Any argument prints the usage line.

## NOTES

The command does not support process selection, user selection, or format
options. `ps --help` and `ps --version` are not available.

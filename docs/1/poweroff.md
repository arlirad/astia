# poweroff(1)

## NAME

poweroff - request system power-off

## SYNOPSIS

```text
poweroff
poweroff --help
poweroff --version
```

## DESCRIPTION

Request the Astia power-off transition through the native power operation.
The kernel performs the platform transition and permission check. A
successful transition does not return to the caller.

## OPTIONS

- `-h`, `--help`: Print the command help when it is the sole argument.
- `--version`: Print the Astia coreutils version when it is the sole argument.

No other options are accepted.

## OUTPUT

No output is produced before a successful transition.

## EXIT STATUS

- `0`: The transition was requested and did not return.
- `1`: The kernel rejected the operation, the platform failed, or the
  operation returned unexpectedly.
- `2`: Arguments were supplied.

## ERRORS

Diagnostics are written to standard error. A negative kernel result is
reported with the corresponding system error text. If the power operation
returns to the command, the command reports
`poweroff: power transition returned unexpectedly`.

## NOTES

The command does not perform a userspace permission check. Authorization is
enforced by the kernel.

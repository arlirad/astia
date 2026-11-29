# id(1)

## NAME

id - print effective user and group identity

## SYNOPSIS

```text
id
id --help
id --version
```

## DESCRIPTION

Print the effective user ID, effective group ID, and supplementary group
list with account and group names where they can be resolved.

Supplementary groups are read with `getgroups` into a fixed array of 16
entries. An unresolvable group ID is printed numerically.

## OPTIONS

- `-h`, `--help`: Print the command help when it is the first argument.
- `--version`: Print the Astia coreutils version when it is the first argument.

There are no identity-selection options such as `-u`, `-g`, or `-G`.

## OUTPUT

One line in this form:

```text
uid=UID(NAME) gid=GID(NAME) groups=GID(NAME)[,GID(NAME)...]
```

## EXIT STATUS

- `0`: The identity was printed.
- `1`: The effective account or group could not be resolved, supplementary
  groups could not be read, or writing failed.
- `2`: An unexpected argument was supplied.

## ERRORS

Diagnostics are written to standard error. Resolution failures print
`id: cannot resolve effective account`; a supplementary-group failure prints
`id: cannot read supplementary groups`.

## NOTES

Only effective IDs are reported. The command does not support a user operand
or a real-ID mode.

# whoami(1)

## NAME

whoami - print the effective account name

## SYNOPSIS

```text
whoami
whoami --help
whoami --version
```

## DESCRIPTION

Resolve the effective user ID to an account name and write the name to
standard output.

## OPTIONS

- `-h`, `--help`: Print the command help when it is the first argument.
- `--version`: Print the Astia coreutils version when it is the first argument.

No other options are accepted.

## OUTPUT

One line containing the effective account name.

## EXIT STATUS

- `0`: The name was printed.
- `1`: The effective account could not be resolved or writing failed.
- `2`: An unexpected argument was supplied.

## ERRORS

Diagnostics are written to standard error. An unresolved account prints
`whoami: cannot resolve effective account`. An unexpected argument prints
the usage line.

## NOTES

The command uses the effective UID, not the real UID. It does not support a
user operand.

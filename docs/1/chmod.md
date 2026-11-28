# chmod(1)

## NAME

chmod - change file mode bits

## SYNOPSIS

```text
chmod [-R] MODE FILE...
chmod --help
chmod --version
```

## DESCRIPTION

Change the permission bits of each FILE to MODE. MODE is either an octal
number no greater than `07777` or a symbolic mode.

A symbolic mode is one or more clauses separated by commas. Each clause has
an optional `u`, `g`, `o`, or `a` prefix, an operator `+`, `-`, or `=`, and
zero or more permission letters `r`, `w`, `x`, `X`, `s`, `t`, `u`, `g`, or
`o`. A clause without an explicit prefix applies to all classes and filters
the bits being set through the process umask. The `X` permission sets execute
only for directories or files that already have an execute bit. The `u`, `g`,
and `o` letters copy the corresponding class from the current mode.

With `-R`, every directory operand is changed and then traversed. Symbolic
links are not traversed.

## OPTIONS

- `-R`, `--recursive`: Change directory trees recursively.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

No output is produced on success.

## EXIT STATUS

- `0`: Every requested change succeeded.
- `1`: A mode was invalid or a file could not be inspected or changed.
- `2`: MODE or FILE operands are missing.

## ERRORS

Diagnostics are written to standard error. An invalid symbolic or octal mode
prints `chmod: invalid mode`. Filesystem failures use the system error text.
Processing continues with later operands where the command structure allows
it.

## NOTES

An operand beginning with `-` is treated as an option unless it also parses as
a valid symbolic mode.

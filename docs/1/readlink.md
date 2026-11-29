# readlink(1)

## NAME

readlink - print a symbolic link target

## SYNOPSIS

```text
readlink LINK
readlink --help
readlink --version
```

## DESCRIPTION

Write the target stored in the symbolic link LINK to standard output. The
link is not followed. Exactly one operand is required.

The target is read into a buffer sized from `PATH_MAX`. A target that fills the
buffer is read again with a doubled buffer, up to a cap of `4 * PATH_MAX`
bytes: link targets shorter than that cap are printed in full, and a target at
or over the cap is reported with a "File name too long" diagnostic and exit
status 1 instead of being truncated.

## OPTIONS

- `-h`, `--help`: Print the command help when it is the sole argument.
- `--version`: Print the Astia coreutils version when it is the sole argument.

No other options are accepted.

## OUTPUT

One line containing the link target.

## EXIT STATUS

- `0`: The target was printed.
- `1`: The link could not be read or output failed.
- `2`: The operand count is invalid.

## ERRORS

Diagnostics are written to standard error. Read failures use the system error
text. An invalid operand count prints the usage line.

## NOTES

The command does not support canonicalization or existence checks. It does
not accept multiple operands.

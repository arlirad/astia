# ln(1)

## NAME

ln - create hard or symbolic links

## SYNOPSIS

```text
ln [-s] [-f] TARGET LINK_NAME
ln --help
ln --version
```

## DESCRIPTION

Create a link named LINK_NAME that refers to TARGET. A hard link is created
by default. `-s` creates a symbolic link.

If LINK_NAME is an existing directory, the link is created inside that
directory with the final component of TARGET as its name.

`-f` replaces an existing destination when the link operation reports that
the destination already exists. The destination is unlinked and the link is
attempted again.

Short options may be combined, and `--` ends option parsing. Exactly two
operands are required.

## OPTIONS

- `-s`, `--symbolic`: Create a symbolic link.
- `-f`, `--force`: Replace an existing destination link.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

No output is produced on success.

## EXIT STATUS

- `0`: The link was created.
- `1`: The target or link operation failed.
- `2`: The option or operand form is invalid.

## ERRORS

Diagnostics are written to standard error. Filesystem failures use the
system error text. An unknown option or an operand count other than two
prints the usage line.

## NOTES

The command does not support a directory-only mode or a no-dereference mode.
TARGET is stored in the link as given; it is not resolved by `ln`.

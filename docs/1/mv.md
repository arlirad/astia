# mv(1)

## NAME

mv - move or rename a file

## SYNOPSIS

```text
mv SOURCE DEST
mv --help
mv --version
```

## DESCRIPTION

Move SOURCE to DEST. If DEST is an existing directory, SOURCE is moved inside
it with its final component as the name.

The command first calls `rename`. A same-filesystem move is a single atomic
rename. When `rename` reports `EXDEV`, a regular file is copied to a temporary
entry in the destination directory, fsynced, closed, and renamed over the
destination. A symbolic link is recreated under a temporary name and renamed
the same way. The source is removed only after that rename succeeds.

A directory is never copied across filesystems: the command fails with
`mv: cannot move a directory across filesystems`, leaves the source and
destination unchanged, and exits `1`.

Exactly two operands are required.

## OPTIONS

- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

No output is produced on success.

## EXIT STATUS

- `0`: The move succeeded.
- `1`: The source could not be moved, the destination could not be written,
  or an unknown option was supplied.
- `2`: The operand count is invalid.

## ERRORS

Diagnostics are written to standard error. Reported conditions include
`mv: unknown option`, `mv: source`, `mv: destination`, and
`mv: cannot move a directory across filesystems`.

## NOTES

The final cross-filesystem replacement is atomic, but the preceding copy is
not. The fallback does not preserve ownership, timestamps, or extended
attributes. The command does not support interactive, no-clobber, or force
options.

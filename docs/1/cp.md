# cp(1)

## NAME

cp - copy files and directory trees

## SYNOPSIS

```text
cp [-r] SOURCE DEST
cp --help
cp --version
```

## DESCRIPTION

Copy SOURCE to DEST. If DEST is an existing directory, the copy is created
inside it with the final component of SOURCE as its name.

A directory SOURCE requires `-r`. Without `-r`, a directory source is
rejected. Recursive copies recreate directory entries and recreate symbolic
links as symbolic links. A directory cannot be copied into itself.

SOURCE or DEST may be `-`, naming standard input or standard output. When DEST
names an existing regular file, the file is truncated before it is written.
Copying a file onto itself is rejected.

## OPTIONS

- `-r`, `--recursive`: Copy directory trees recursively.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

No output is produced on success.

## EXIT STATUS

- `0`: The copy succeeded.
- `1`: A source or destination operation failed.
- `2`: The operand count is invalid.

## ERRORS

Diagnostics are written to standard error. Reported conditions include
`cp: unknown option`, `cp: source`, `cp: destination`,
`cp: source and destination are the same file`,
`cp: omitting directory (use -r)`, and
`cp: cannot copy a directory into itself`.

## NOTES

Created files use the source permission bits filtered by the process umask.
The command does not preserve ownership, timestamps, or extended attributes.
Recursive traversal uses an explicit stack and does not follow symbolic links
inside the copied tree.

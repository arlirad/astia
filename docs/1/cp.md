# cp(1)

## NAME

cp - copy files and directories

## SYNOPSIS

```text
cp [OPTION]... [-T] SOURCE DEST
cp [OPTION]... SOURCE... DIRECTORY
cp [OPTION]... -t DIRECTORY SOURCE...
cp --help
cp --version
```

## DESCRIPTION

Copy SOURCE to DEST, or multiple SOURCE(s) to DIRECTORY. A SOURCE or DEST of
`-` is standard input or standard output. Directories require `-r`/`-R` or
`-a`.

Copying a file onto itself (directly or through a link) is an error.
Without `-r`, a directory operand is refused.

A symbolic link named on the command line is followed by default; links
found inside a recursive walk are copied as links.

## OPTIONS

- `-a`, `--archive`: Same as `-dR --preserve=all`.
- `-d`: Same as `--no-dereference --preserve=links`.
- `-f`, `--force`: If an existing destination cannot be opened, remove it
  and try again.
- `-i`, `--interactive`: Prompt before overwrite.
- `-l`, `--link`: Hard link files instead of copying.
- `-s`, `--symbolic-link`: Make symbolic links instead of copying.
- `-L`, `--dereference`: Always follow symbolic links in SOURCE.
- `-H`: Follow command-line symbolic links in SOURCE.
- `-P`, `--no-dereference`: Never follow symbolic links in SOURCE.
- `-p`, `--preserve[=ATTR_LIST]`: Preserve mode and timestamps (`mode` and
  `timestamps` are what Astia keeps; other attributes are accepted and
  ignored).
- `-n`, `--no-clobber`: Do not overwrite an existing file.
- `-R`, `-r`, `--recursive`: Copy directories recursively.
- `-t`, `--target-directory=DIRECTORY`: Copy all SOURCE arguments into
  DIRECTORY.
- `-T`, `--no-target-directory`: Treat DEST as a normal file.
- `-u`, `--update`: Copy only when SOURCE is newer than the destination or
  the destination is missing.
- `-v`, `--verbose`: Explain what is being done.
- `-x`: One file system (accepted, no effect).
- `--strip-trailing-slashes`: Remove trailing slashes from each SOURCE.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

With `-v`, `'SOURCE' -> 'DEST'` for each copied file.

## EXIT STATUS

- `0`: Every source was copied (or deliberately skipped).
- `1`: A copy failed, a target was not a directory, or a prompt was
  declined.

## NOTES

Prompts are written to standard error and read from standard input:
`cp: overwrite 'DEST'? `. With `-p` a directory's mode and timestamps are
restored after its subtree is complete.

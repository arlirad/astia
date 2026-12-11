# mv(1)

## NAME

mv - move (rename) files

## SYNOPSIS

```text
mv [OPTION]... [-T] SOURCE DEST
mv [OPTION]... SOURCE... DIRECTORY
mv [OPTION]... -t DIRECTORY SOURCE...
mv --help
mv --version
```

## DESCRIPTION

Rename SOURCE to DEST, or move SOURCE(s) into DIRECTORY. When the
destination is an existing directory (and `-T` is not given) each source is
moved into it under its base name.

A move within one filesystem is a rename. Across filesystems regular files
and symbolic links are copied and the source removed; a directory is
refused rather than half-moved.

Moving a file onto itself is an error.

## OPTIONS

- `-b`, `--backup[=CONTROL]`: Make a backup of each existing destination
  file.
- `-f`, `--force`: Do not prompt before overwriting (the default).
- `-i`, `--interactive`: Prompt before overwrite.
- `-n`, `--no-clobber`: Do not overwrite an existing file.
- `-S`, `--suffix=SUFFIX`: Override the usual backup suffix (`~`).
- `-t`, `--target-directory=DIRECTORY`: Move all SOURCE arguments into
  DIRECTORY.
- `-T`, `--no-target-directory`: Treat DEST as a normal file.
- `-u`, `--update`: Move only when SOURCE is newer than the destination or
  the destination is missing.
- `-v`, `--verbose`: Explain what is being done.
- `-Z`, `--context`: Accepted and ignored (no SELinux).
- `--strip-trailing-slashes`: Remove trailing slashes from each SOURCE.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

The last of `-f`, `-i` and `-n` wins.

## OUTPUT

With `-v`, `renamed 'SOURCE' -> 'DEST'` for each moved file.

## EXIT STATUS

- `0`: Every source was moved (or deliberately skipped).
- `1`: A move failed, a destination was not a directory, or a prompt was
  declined.

## NOTES

Prompts are written to standard error and read from standard input:
`mv: overwrite 'DEST'? `.

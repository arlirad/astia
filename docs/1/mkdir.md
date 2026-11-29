# mkdir(1)

## NAME

mkdir - create directories

## SYNOPSIS

```text
mkdir [-p] DIRECTORY...
mkdir --help
mkdir --version
```

## DESCRIPTION

Create each DIRECTORY with mode `0777` filtered by the process umask.

With `-p`, missing parent directories are created. An existing directory is
accepted, but an existing non-directory path is an error. Without `-p`, an
existing path is an error.

Creating a parent checks that an existing component is a directory before
continuing.

## OPTIONS

- `-p`, `--parents`: Create missing parent directories.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

No output is produced on success.

## EXIT STATUS

- `0`: Every directory exists.
- `1`: A directory could not be created or an existing path is unsuitable.
- `2`: No DIRECTORY operand was supplied.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`mkdir: unknown option`. Path failures use the system error text. Processing
continues with later operands.

## NOTES

The command does not support an explicit mode option. The requested `0777`
bits are filtered by the process umask.

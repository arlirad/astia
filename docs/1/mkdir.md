# mkdir(1)

## NAME

mkdir - create directories

## SYNOPSIS

```text
mkdir [OPTION]... DIRECTORY...
mkdir --help
mkdir --version
```

## DESCRIPTION

Create each DIRECTORY if it does not already exist. Without `-p`, a missing
parent is an error and an existing directory is an error. With `-p`,
missing parents are created as needed and existing directories are accepted
silently.

The final directory's mode is `0777` reduced by the umask, or exactly MODE
when `-m` is given (as `chmod` would set it). With `-p`, only the final
directory gets MODE; parents keep the umask default, and an already
existing final directory is left unchanged.

## OPTIONS

- `-m`, `--mode=MODE`: Set the file mode (as in `chmod`), not `a=rwx` minus
  umask. MODE is octal or symbolic (`u=rwx,g=rx,o=`, `+x`, ...).
- `-p`, `--parents`: No error if existing, make parent directories as
  needed.
- `-v`, `--verbose`: Print a message for each created directory.
- `-Z`, `--context[=CTX]`: Set the SELinux security context. Astia has no
  SELinux, so this is accepted and does nothing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

With `-v`, `mkdir: created directory 'DIR'` for every created directory,
including parents made by `-p`.

## EXIT STATUS

- `0`: Every directory exists afterwards.
- `1`: A directory could not be created, or a mode could not be applied.

## ERRORS

Diagnostics are written to standard error:
`mkdir: cannot create directory 'DIR': REASON` and
`mkdir: cannot set mode of 'DIR': REASON`.

# touch(1)

## NAME

touch - change file timestamps

## SYNOPSIS

```text
touch [OPTION]... FILE...
touch --help
touch --version
```

## DESCRIPTION

Update the access and modification times of each FILE to the current time.
A FILE that does not exist is created empty, unless `-c`. With no time
option both times change; `-a` and `-m` restrict the selection.

## OPTIONS

- `-a`: Change only the access time.
- `-c`, `--no-create`: Do not create any files.
- `-d`, `--date=STRING`: Parse STRING and use it instead of the current
  time. Supported forms: `@SECONDS[.FRACTION]`, `now`, `today`,
  `yesterday`, `tomorrow`, `YYYY-MM-DD[ T]HH:MM[:SS]` and `HH:MM[:SS]`
  (today).
- `-f`: Ignored, for compatibility.
- `-h`, `--no-dereference`: Affect each symbolic link instead of the file it
  references.
- `-m`: Change only the modification time.
- `-r`, `--reference=FILE`: Use FILE's times instead of the current time.
- `-t`, `--stamp=STAMP`: Use `[[CC]YY]MMDDhhmm[.ss]` instead of the current
  time.
- `--time=WORD`: Change only the named time: `atime`, `access`, `use`,
  `mtime` or `modify`.
- `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

Note that `-h` means no-dereference, as in the standard tool; help is only
`--help`.

## EXIT STATUS

- `0`: Every FILE was updated.
- `1`: A FILE could not be created, a timestamp could not be set, or a date
  was invalid.

## NOTES

A `-d` string outside the listed forms is rejected; the standard tool's
full date grammar is not available.

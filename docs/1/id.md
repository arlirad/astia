# id(1)

## NAME

id - print user and group identity

## SYNOPSIS

```text
id [OPTION]... [USER]...
id --help
id --version
```

## DESCRIPTION

Print user and group information for each USER operand, or for the current
process when no USER is given. A USER is an account name or a numeric UID
that exists in the account database.

The default record prints the real user and group IDs, the effective ones
when they differ, and the full group list. The group list starts with the
primary group and continues with the supplementary groups, without
duplicates. Account and group names are printed in parentheses when they can
be resolved.

## OPTIONS

- `-a`: Ignored, for compatibility with other versions.
- `-Z`, `--context`: Print only the security context. Astia has no SELinux,
  so this reports an error and exits.
- `-g`, `--group`: Print only the effective group ID.
- `-G`, `--groups`: Print all group IDs.
- `-n`, `--name`: Print a name instead of a number, for `-u`, `-g` and `-G`.
- `-r`, `--real`: Print the real ID instead of the effective one, with `-u`,
  `-g` or `-G`.
- `-u`, `--user`: Print only the effective user ID.
- `-z`, `--zero`: Delimit entries with NUL instead of whitespace; not
  permitted in the default format.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

Only one of `-u`, `-g`, `-G` and `-Z` may be given.

## OUTPUT

The default record:

```text
uid=UID(NAME) gid=GID(NAME)[ euid=UID(NAME)][ egid=GID(NAME)] groups=GID(NAME)[,GID(NAME)...]
```

`euid=` and `egid=` appear only when they differ from the real IDs. With
`-u`, `-g` or `-G` the selected value is printed alone, terminated by a
newline (or a NUL with `-z`). With `-zG` and several USER operands each record
ends with two NULs.

## EXIT STATUS

- `0`: The identity was printed.
- `1`: An option combination or operand was invalid, a USER was unknown, a
  name could not be resolved, or writing failed.

## ERRORS

Diagnostics are written to standard error, for example
`id: 'nosuch': no such user`, `id: cannot print "only" of more than one
choice`, `id: printing only names or real IDs requires -u, -g, or -G`,
`id: option --zero not permitted in default format`,
`id: --context (-Z) works only on an SELinux-enabled kernel` and
`id: cannot find name for user ID N`.

## NOTES

Unresolvable group IDs are printed as bare numbers, as the standard tool
does.

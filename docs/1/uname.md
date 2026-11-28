# uname(1)

## NAME

uname - print system information

## SYNOPSIS

```text
uname [-a] [-snrvm]
uname --help
uname --version
```

## DESCRIPTION

Print selected fields from the native system identity. With no field option,
the system name is printed.

The fields are system name (`s`), node name (`n`), release (`r`), version
(`v`), and machine (`m`). `-a` or `--all` selects every field. Selected
fields are printed in the fixed order `s`, `n`, `r`, `v`, `m`, separated by
spaces.

Short field options may be combined. An option that is not recognized as a
field letter is an unknown option. An operand that does not begin with `-` is
a usage error.

## OPTIONS

- `-a`, `--all`: Print all fields.
- `-s`: Print the system name.
- `-n`: Print the node name.
- `-r`: Print the release.
- `-v`: Print the version.
- `-m`: Print the machine.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

One line with the selected fields separated by spaces.

## EXIT STATUS

- `0`: The information was printed.
- `1`: System information could not be read, an option letter was unknown,
  or writing failed.
- `2`: A non-option operand was supplied.

## ERRORS

Diagnostics are written to standard error. A lookup failure prints
`uname: cannot read system information`; an unknown letter prints
`uname: unknown option`.

## NOTES

The command does not support processor, hardware-platform, or operating-system
fields beyond the five native identity fields.

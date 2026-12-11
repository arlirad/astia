# tr(1)

## NAME

tr - translate, squeeze, or delete characters

## SYNOPSIS

```text
tr [OPTION]... SET1 [SET2]
tr --help
tr --version
```

## DESCRIPTION

Read standard input and write it transformed to standard output. Without
options, SET1 is translated to SET2, character by character. SET2 is padded
with its last character when shorter than SET1 (unless `-t`).

## OPTIONS

- `-c`, `-C`, `--complement`: Use the complement of SET1.
- `-d`, `--delete`: Delete characters in SET1 instead of translating.
- `-s`, `--squeeze-repeats`: Replace each run of a repeated character with
  one instance. With translation, runs in SET2 are squeezed; otherwise runs
  of SET1.
- `-t`, `--truncate-set1`: Truncate SET1 to the length of SET2.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## SETS

A set is a sequence of characters, ranges (`a-z`), escapes (`\\`, `\a`,
`\b`, `\f`, `\n`, `\r`, `\t`, `\v`, `\NNN` octal), character classes
(`[:alpha:]`, `[:digit:]`, `[:space:]`, ...), equivalence classes (`[=c=]`)
and repeats (`[c*n]`).

## EXIT STATUS

- `0`: The input was transformed.
- `1`: A set was invalid, or reading or writing failed.

## NOTES

With `-d` and no `-s`, only one set may be given.  Byte-oriented:
multi-byte characters are handled as individual bytes. Byte-oriented: multi-byte characters are handled as
individual bytes.

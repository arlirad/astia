# sort(1)

## NAME

sort - sort lines of text

## SYNOPSIS

```text
sort [OPTION]... [FILE]...
sort --help
sort --version
```

## DESCRIPTION

Write the sorted concatenation of all FILE(s) to standard output. With no
FILE, read standard input; `-` also names standard input.

The default comparison is byte order in the C locale. Ordering options
change it, and `-k` restricts it to key fields. Unless `-s` is given, lines
whose keys compare equal are ordered by a final whole-line byte comparison.
The sort is stable, so `-s` keeps the input order of equal keys and `-u`
keeps the first of each equal run.

## ORDERING OPTIONS

- `-b`, `--ignore-leading-blanks`: Ignore leading blanks.
- `-d`, `--dictionary-order`: Consider only blanks and alphanumeric
  characters.
- `-f`, `--ignore-case`: Fold lower case to upper case.
- `-g`, `--general-numeric-sort`: Compare as general numerical values
  (exponents, infinities; unparsable text sorts first).
- `-h`, `--human-numeric-sort`: Compare human readable numbers (`2K`, `1G`).
- `-i`, `--ignore-nonprinting`: Consider only printable characters.
- `-M`, `--month-sort`: Compare `(unknown) < JAN < ... < DEC`.
- `-n`, `--numeric-sort`: Compare by string numerical value.
- `-r`, `--reverse`: Reverse the result of comparisons.
- `-V`, `--version-sort`: Natural sort of version numbers within text.

## OTHER OPTIONS

- `-c`, `--check`: Check that the input is sorted; do not sort.
- `-C`, `--check-quiet`: Like `-c` but do not report the first disorder.
- `-k`, `--key=KEYDEF`: Sort by a key. KEYDEF is
  `F[.C][OPTS][,F[.C][OPTS]]`: field and character positions (1-based) and
  optional modifiers `bdfgiMhnRrV`. A key with any ordering modifier uses
  only its own, otherwise it inherits the global options.
- `-m`, `--merge`: Merge already sorted files.
- `-o`, `--output=FILE`: Write the result to FILE instead of standard
  output.
- `-s`, `--stable`: Disable the last-resort comparison.
- `-t`, `--field-separator=SEP`: Use SEP instead of the non-blank to blank
  transition.
- `-u`, `--unique`: Output only the first line of each run of equal keys.
- `-z`, `--zero-terminated`: Line delimiter is NUL, not newline.
- `--sort=WORD`: Select an ordering: `general-numeric`, `human-numeric`,
  `month`, `numeric` or `version` (random is not supported).
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## EXIT STATUS

- `0`: The output was written (for `-c`, the input was sorted).
- `1`: `-c` found disorder (or a duplicate with `-u`).
- `2`: An option, key or file was invalid, or writing failed.

## NOTES

Fields without `-t` are runs of non-blank characters; with `-t` every byte
after the separator starts a new field. Lines are always terminated on
output, and the last, unterminated input line is completed.

# ls(1)

## NAME

ls - list directory contents

## SYNOPSIS

```text
ls [-aAl] [FILE]...
ls --help
ls --version
```

## DESCRIPTION

List directory contents. With no operand, list `.`. File operands are listed
by name. Directory operands are listed after non-directory operands, and a
directory heading is printed when there is more than one operand.

Entries within a directory are sorted by bytewise name comparison. `-a`
includes `.` and `..`; `-A` includes other dot files but excludes `.` and
`..`.

`-l` prints one entry per line with mode, link count, numeric owner ID,
numeric group ID, size, modification time, name, and the target of a symbolic
link. The detailed listing does not follow symbolic link operands.

Output is colored only when standard output is a terminal and `NO_COLOR` is
not present: directories blue, symbolic links cyan, executable files green
and device nodes bright yellow. Column layout is used only when standard
output is a terminal and its width is available.

## OPTIONS

- `-a`, `--all`: Include `.` and `..` and other dot files.
- `-A`, `--almost-all`: Include dot files except `.` and `..`.
- `-l`, `--long`: Use the detailed listing format.
- `--`: End option parsing.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

Short options may be combined.

## OUTPUT

A sorted list of names, a column layout, or the detailed long format.
Directory headings use `directory:`.

## EXIT STATUS

- `0`: Every operand was listed.
- `1`: An operand or directory could not be read or written.

## ERRORS

Diagnostics are written to standard error. An unknown option prints
`ls: unknown option`. Filesystem failures use the system error text.

## NOTES

The command uses numeric owner and group IDs in long format. It does not
support recursive listing, sorting selection, human-readable sizes, or
time-based ordering. Colors cannot be configured; `NO_COLOR` only disables
them.

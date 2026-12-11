# rm(1)

## NAME

rm - remove files and directories

## SYNOPSIS

```text
rm [OPTION]... FILE...
rm --help
rm --version
```

## DESCRIPTION

Remove each FILE. A directory requires `-r`/`-R` (remove its contents and
then it) or `-d` (remove an empty directory); otherwise it is rejected.

Recursive removal opens directories with no-follow semantics and checks the
identity of each directory before removing it. Symbolic links are never
traversed. The filesystem root is refused unless `--no-preserve-root` is
given, and the operands `.` and `..` are always refused.

## OPTIONS

- `-d`, `--dir`: Remove empty directories.
- `-f`, `--force`: Ignore nonexistent files and arguments, never prompt.
- `-i`: Prompt before every removal.
- `-I`: Prompt once before removing more than three files, or when removing
  recursively.
- `--interactive[=WHEN]`: Prompt according to WHEN: `never`, `once` (like
  `-I`) or `always` (like `-i`); without WHEN, prompt always.
- `-r`, `-R`, `--recursive`: Remove directory trees recursively.
- `-v`, `--verbose`: Print a message for each removed entry.
- `--preserve-root`: Do not remove `/` (the default).
- `--no-preserve-root`: Do not treat `/` specially.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

The last of `-f`, `-i` and `-n`-style options wins.

## OUTPUT

With `-v`, `removed 'FILE'` for files and `removed directory 'DIR'` for
directories, in removal order (children before their directory).

## EXIT STATUS

- `0`: Every operand was removed (or ignored under `-f`).
- `1`: At least one operand could not be removed, or a prompt was declined
  where a removal was still pending.

## NOTES

Prompts are written to standard error and read from standard input:
`rm: remove regular file 'x'? `, `rm: remove directory 'x'? ` and
`rm: descend into directory 'x'? `.

# ln(1)

## NAME

ln - make links between files

## SYNOPSIS

```text
ln [OPTION]... [-T] TARGET LINK_NAME
ln [OPTION]... TARGET
ln [OPTION]... TARGET... DIRECTORY
ln [OPTION]... -t DIRECTORY TARGET...
ln --help
ln --version
```

## DESCRIPTION

In the first form, create a link to TARGET named LINK_NAME. In the second,
create a link to TARGET in the current directory. In the third and fourth
forms, create a link to each TARGET inside DIRECTORY.

Hard links are made by default; `-s` makes symbolic links. A symbolic link
may point at a name that does not exist yet.

## OPTIONS

- `-b`, `--backup[=CONTROL]`: Make a backup of each existing destination
  file.
- `-d`, `-F`, `--directory`: Allow the superuser to attempt hard links to
  directories.
- `-f`, `--force`: Remove existing destination files.
- `-i`, `--interactive`: Prompt whether to remove destinations.
- `-L`, `--logical`: Dereference TARGETs that are symbolic links when making
  hard links.
- `-n`, `--no-dereference`: Treat LINK_NAME as a normal file when it is a
  symbolic link to a directory.
- `-P`, `--physical`: Make hard links directly to symbolic links (the
  default).
- `-r`, `--relative`: Create symbolic links relative to the link location.
  Requires `-s`.
- `-s`, `--symbolic`: Make symbolic links instead of hard links.
- `-S`, `--suffix=SUFFIX`: Override the usual backup suffix (`~`).
- `-t`, `--target-directory=DIRECTORY`: Create the links in DIRECTORY.
- `-T`, `--no-target-directory`: Treat LINK_NAME as a normal file always.
- `-v`, `--verbose`: Print the name of each linked file.
- `-h`, `--help`: Print the command help.
- `--version`: Print the Astia coreutils version.

## OUTPUT

With `-v`, `'LINK' -> 'TARGET'` for symbolic links and `'LINK' => 'TARGET'`
for hard links.

## EXIT STATUS

- `0`: Every link was created (or the replacement was declined).
- `1`: A link could not be created, a target was inaccessible, or a
  directory operand was invalid.

## ERRORS

Diagnostics are written to standard error, for example
`ln: failed to create hard link 'NAME': File exists` and
`ln: failed to create symbolic link 'NAME': REASON`.

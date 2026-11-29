# false(1)

## NAME

false - return an unsuccessful status

## SYNOPSIS

```text
false
false --help
false --version
```

## DESCRIPTION

Return status `1`. Arguments other than a sole `--help` or `--version` are
ignored.

## OPTIONS

- `-h`, `--help`: Print the command help when it is the sole argument.
- `--version`: Print the Astia coreutils version when it is the sole argument.

## OUTPUT

No output is produced.

## EXIT STATUS

- `0`: `--help` or `--version` was requested.
- `1`: Every other invocation.

## ERRORS

There are no diagnostics.

## NOTES

The command does not parse options; all other arguments are ignored.

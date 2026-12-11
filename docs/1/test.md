# test(1)

## NAME

test - evaluate an expression, and `[` - the same program with a bracket

## SYNOPSIS

```text
test EXPRESSION
[ EXPRESSION ]
test --help
test --version
```

## DESCRIPTION

Evaluate EXPRESSION and exit with a true or false status. The bracket form
must end with `]`.

The expression language follows POSIX: `!` negates, `-a` is conjunction,
`-o` is disjunction, and parentheses group. `!` binds tighter than `-a`,
which binds tighter than `-o`. One to four arguments follow the historical
POSIX rules (for example `test -n STRING`, `test STRING1 = STRING2` or
`test ! EXPRESSION`), and longer expressions use the full grammar.

## PRIMARIES

Unary: `-e` `-f` `-d` `-h`/`-L` `-p` `-S` `-b` `-c` `-s` `-r` `-w` `-x` `-g`
`-u` `-k` `-O` `-G` `-N` `-t FD` `-z STRING` `-n STRING`.

Binary: `=` `==` `!=` `<` `>` (strings), `-eq` `-ne` `-lt` `-le` `-gt` `-ge`
(integers), `-nt` `-ot` `-ef` (file times and identity).

A single STRING is true when nonempty.

## EXIT STATUS

- `0`: The expression is true.
- `1`: The expression is false.
- `2`: The expression is malformed (missing argument, bad integer).

## NOTES

`[` requires the closing `]`; without it the command reports
`[: missing ']'` and exits `2`.

# login(1)

## NAME

login - start a local account session

## SYNOPSIS

```text
login
```

## DESCRIPTION

Read a user name from the controlling terminal and start the account shell.
The command requires standard input to be a terminal and accepts no
arguments.

The account is read from `/etc/passwd`, and supplementary groups are read
from `/etc/group`. Only the `x` password convention or an explicitly empty
password field is accepted. After resolving the account, the command installs
supplementary groups and the account GID and UID, creates a new session,
attaches it to the controlling terminal, changes to the account home
directory, and executes the account shell.

The shell environment contains `HOME`, `SHELL`, `USER`, and `PATH=/bin`.

## OPTIONS

There are no options.

## OUTPUT

The command writes the `login: ` prompt to standard output. Account and
session errors are written to standard error. The account shell owns output
after a successful `execve`.

## EXIT STATUS

- `0`: The shell was executed.
- `1`: The terminal, account, password field, credentials, session, home
  directory, or shell execution failed.
- `2`: Arguments were supplied.

## ERRORS

Diagnostics use the `login:` prefix. Reported conditions include a missing
controlling terminal, an invalid or unknown user name, an unsupported
password field, too many supplementary groups, credential or session
failures, a missing home directory, and failure to execute the shell.

## NOTES

There is no PAM, shadow, crypt, network, or password backend. The command
accepts at most 16 supplementary groups. It does not support a user-name
argument or a command to run after login.

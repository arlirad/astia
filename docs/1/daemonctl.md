# daemonctl(1)

## NAME

daemonctl - control the Astia daemon supervisor

## SYNOPSIS

```text
daemonctl status
daemonctl start
daemonctl stop
daemonctl restart
daemonctl validate
daemonctl list
daemonctl config validate
daemonctl config list
```

## DESCRIPTION

Send a request to the Astia daemon supervisor over its Unix stream control
socket. The primary socket path is `/run/daemon.sock`; `/tmp/daemon.sock` is
tried as a fallback.

The command retries a short transient connect window before reporting the
daemon as unavailable. A successful `OK` response is written to standard
output without the `OK` prefix. A non-success response is written to standard
error and returns status `1`.

`validate` and `list` are aliases for `config validate` and `config list`.

## COMMANDS

- `status`: Request supervisor status.
- `start`: Start the supervised service set.
- `stop`: Stop the supervised service set.
- `restart`: Restart the supervised service set.
- `validate`, `config validate`: Validate the supervisor configuration.
- `list`, `config list`: List the supervisor configuration.

## OUTPUT

The supervisor response body is written to standard output for a successful
request. Error text from the supervisor is written to standard error.

## EXIT STATUS

- `0`: The supervisor accepted the request.
- `1`: The daemon was unavailable, the request or response failed, or the
  supervisor returned an error.
- `2`: The command line is invalid.

## ERRORS

Diagnostics use the `daemonctl:` prefix and include the errno value for
connection and protocol failures. An unknown command prints the usage line. A
failed standard-output write prints the system error text and returns `1`.

## NOTES

`daemonctl` has no `--help` or `--version` option. The command does not read
the configuration file itself; validation and listing are performed by the
supervisor.

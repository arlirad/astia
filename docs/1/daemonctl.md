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
daemonctl enable NAME
daemonctl disable NAME
daemonctl config validate
daemonctl config list
```

## DESCRIPTION

Send a request to the Astia daemon supervisor over its Unix stream control
socket. The primary socket path is `/run/daemon.sock`; `/tmp/daemon.sock` is
tried as a fallback.

The supervisor reads enabled units from `/etc/daemond/` and disabled units from
`/etc/daemond/disabled/`. A package can install a unit in the disabled
directory so it is available without being started. `daemonctl enable` moves a
unit into `/etc/daemond/` and starts it; `daemonctl disable` stops the service
and moves its file back to `/etc/daemond/disabled/`, so the choice survives a
reboot. `start` only starts units that are not disabled.

The command retries a short transient connect window before reporting the
daemon as unavailable. A successful `OK` response is written to standard
output without the `OK` prefix. A non-success response is written to standard
error and returns status `1`.

`validate` and `list` are aliases for `config validate` and `config list`.

## COMMANDS

- `status`: Request supervisor status. A disabled unit is reported with
  `state=disabled`.
- `start`: Start the enabled supervised service set; disabled units stay
  stopped.
- `stop`: Stop the supervised service set.
- `restart`: Restart the supervised service set.
- `validate`, `config validate`: Validate the supervisor configuration.
- `list`, `config list`: List every configured unit, including disabled ones.
- `enable NAME`: Move `NAME` from the disabled directory to `/etc/daemond/`
  and start it.
- `disable NAME`: Stop `NAME` and move it to `/etc/daemond/disabled/`.

A unit name must be shorter than 64 bytes and contain only letters, digits,
`.`, `_` and `-`. A name with whitespace, control bytes or path separators is
rejected with status `2` before a request is sent.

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

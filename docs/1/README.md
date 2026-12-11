# Userspace commands

Section 1 documents the native userspace commands. Each page describes the
behavior implemented by the command source, including its exit statuses and
known limits.

## Conventions

Command pages use man(1)-style sections. A synopsis lists only the supported
operand forms. `--help` and `--version` are available only where a page says
so; several small commands do not implement them.

Diagnostics are written to standard error. A usage error normally returns
`2`, while an operation or I/O failure normally returns `1`. Commands with a
match-style result or an execution fallback document their own statuses.

File operands name paths in the Astia filesystem. Where a page documents `-`,
the operand means standard input or standard output rather than a literal
file name.

## Coreutils

Text and stream commands:

- [`cat`](cat.md)
- [`cut`](cut.md)
- [`echo`](echo.md)
- [`grep`](grep.md)
- [`head`](head.md)
- [`printf`](printf.md)
- [`seq`](seq.md)
- [`sort`](sort.md)
- [`tail`](tail.md)
- [`tee`](tee.md)
- [`tr`](tr.md)
- [`wc`](wc.md)
- [`xargs`](xargs.md)

Filesystem commands:

- [`basename`](basename.md)
- [`chmod`](chmod.md)
- [`cp`](cp.md)
- [`dirname`](dirname.md)
- [`find`](find.md)
- [`ln`](ln.md)
- [`ls`](ls.md)
- [`mkdir`](mkdir.md)
- [`mv`](mv.md)
- [`readlink`](readlink.md)
- [`rm`](rm.md)
- [`touch`](touch.md)

Process and account commands:

- [`env`](env.md)
- [`id`](id.md)
- [`login`](login.md)
- [`ps`](ps.md)
- [`pwd`](pwd.md)
- [`whoami`](whoami.md)

System commands:

- [`poweroff`](poweroff.md)
- [`reboot`](reboot.md)
- [`true`](true.md)
- [`false`](false.md)
- [`test`](test.md)
- [`uname`](uname.md)

Service command:

- [`daemonctl`](daemonctl.md)

## Module-management commands

The Astia-specific module and network commands are documented separately:

- [`modopen`](modopen.md) loads and publishes a kernel module image.
- [`modls`](modls.md) lists the published module snapshot.
- [`modclose`](modclose.md) quiesces and unloads a module.
- [`modstat`](modstat.md) prints one module snapshot.
- [`netctl`](netctl.md) shows and configures network interfaces.

## Filesystem commands

- [`mount`](mount.md) attaches a filesystem to a directory.
- [`umount`](umount.md) detaches the filesystem mounted on a directory.

The coreutils are built by `utils/coreutils/build.sh` and are installed in
`/bin` by the developer userspace image workflow. All module-management and
filesystem commands require effective UID 0; `netctl` mutations require
effective UID 0 as well.

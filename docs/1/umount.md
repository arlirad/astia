# umount

Unmount a filesystem mounted on a directory.

## Synopsis

```text
umount TARGET
umount --help
umount --version
```

`TARGET` is the mount point, as it was passed to [`mount`](mount.md).

## Behavior

The kernel resolves `TARGET` in the caller's namespace and detaches the
filesystem mounted there. It refuses to unmount the root, a mount point with
open files or active operations, and a mount point that has another mount
below it, reporting `Device or resource busy` (`EBUSY`). A path that is not a
mount point reports `No such entry` (`ENOENT`).

Unmounting requires effective UID 0; without it the command reports `Operation
not permitted (error=EPERM)`.

## Exit status

- `0`: The filesystem was unmounted.
- `1`: The kernel rejected the unmount.
- `2`: The command line is invalid.

Error details are written to standard error.

## Examples

```sh
umount /tmp/scratch
```

See also [`mount`](mount.md).

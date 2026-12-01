# mount

Mount a filesystem on a directory.

## Synopsis

```text
mount TYPE TARGET
mount TYPE TARGET SOURCE
mount --help
mount --version
```

`TYPE` names a filesystem the kernel published (`tmpfs`, `devfs`, `initrd`,
`overlay`, `ext4`, ...). `SOURCE` is the device or image the filesystem reads,
for types that need one; `tmpfs` ignores it.

## Behavior

The kernel resolves `TARGET` in the caller's namespace and attaches the new
filesystem there. `TARGET` must be an existing directory unless the kernel
already knows it as a mount point. The kernel rejects an unknown `TYPE` with
`No such device` and a short read-only filesystem with `Read-only file
system`.

Mounting requires effective UID 0; without it the command reports `Operation
not permitted (error=EPERM)`.

## Exit status

- `0`: The filesystem was mounted.
- `1`: The kernel rejected the mount.
- `2`: The command line is invalid.

Error details are written to standard error. The mount stays attached for the
whole kernel lifetime until `umount` removes it.

## Examples

```sh
mkdir /tmp/scratch
mount tmpfs /tmp/scratch
printf 'hello\n' >/tmp/scratch/file
umount /tmp/scratch
```

See also [`umount`](umount.md).

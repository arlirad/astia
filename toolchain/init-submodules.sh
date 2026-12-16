#!/bin/sh
# Initialize the component submodules that belong to the Astia tree itself:
# kernel, libc, loader, init, daemond, the package manager and service, the
# userspace utilities, the portal, mountd and devd.
#
# Every component is required, so every build
# starts by checking them out at the pinned commits.  The script is idempotent;
# it does nothing when the components are already present.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)

components='kernel libc dl init daemond pkg pkgsrv utils/coreutils utils/sysutils utils/astiautils frontend mountd devd'

# shellcheck disable=SC2086
exec git -C "$root" submodule update --init --depth 1 $components

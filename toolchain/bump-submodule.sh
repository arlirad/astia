#!/bin/sh
# Move a component submodule to a commit from its own repository.
#
#   usage: toolchain/bump-submodule.sh PATH [REF]
#
# PATH is the submodule path (kernel, libc, dl, init, daemond, pkg, pkgsrv,
# utils/coreutils, utils/sysutils, frontend) and REF defaults to origin/main,
# which is where a merged component pull request lands.  The new commit is
# staged; commit the pin with a message that names the change.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)

if [ "$#" -lt 1 ]; then
    echo "usage: $0 PATH [REF]" >&2
    exit 2
fi

path=$1
ref=${2:-origin/main}

case "$path" in
kernel | libc | dl | init | daemond | pkg | pkgsrv | utils/coreutils | utils/sysutils | frontend) ;;
*)
    echo "bump-submodule: $path is not a component submodule" >&2
    exit 2
    ;;
esac

git -C "$root" submodule update --init --depth 1 -- "$path"
git -C "$root/$path" fetch --quiet --depth 1 origin "$ref"
git -C "$root/$path" checkout --quiet --detach FETCH_HEAD
git -C "$root" add "$path"

commit=$(git -C "$root/$path" rev-parse --short HEAD)
echo "bump-submodule: $path -> $commit"
git -C "$root" diff --cached --submodule=short -- "$path"

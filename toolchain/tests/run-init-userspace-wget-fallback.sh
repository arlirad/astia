#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
init_script=$root/toolchain/init-userspace.sh
tmp=$(mktemp -d /tmp/astia-wget-fallback.XXXXXX)
trap 'rm -rf "$tmp"' EXIT INT TERM

fail() {
    echo "wget fallback check: $1" >&2
    exit 1
}

sh -n "$init_script" || fail "syntax error in $init_script"

mirror_work=$tmp/mirror-work
mkdir -p "$mirror_work"
git -C "$mirror_work" init -q
git -C "$mirror_work" config user.email check@example.invalid
git -C "$mirror_work" config user.name check
printf 'wget fixture\n' >"$mirror_work/README"
git -C "$mirror_work" add README
git -C "$mirror_work" commit -q -m 'wget fixture'
tag=v1.25.0
git -C "$mirror_work" tag -a "$tag" -m "$tag"
pin=$(git -C "$mirror_work" rev-parse "$tag^{}")
printf 'later\n' >>"$mirror_work/README"
git -C "$mirror_work" commit -qam 'later wget fixture'
later=$(git -C "$mirror_work" rev-parse HEAD)

mirror=$tmp/mirror.git
git clone -q --bare "$mirror_work" "$mirror"

project=$tmp/project
mkdir -p "$project"
git -C "$project" init -q
git -C "$project" config user.email check@example.invalid
git -C "$project" config user.name check
git -C "$project" update-index --add --cacheinfo "160000,$pin,user/wget"
git -C "$project" config -f .gitmodules submodule.user/wget.path user/wget
git -C "$project" config -f .gitmodules \
    submodule.user/wget.url "file://$tmp/unreachable/wget.git"
git -C "$project" add .gitmodules
git -C "$project" commit -q -m fixture

ASTIA_INIT_USERSAPCE_LIB_ONLY=1 . "$init_script"

root=$project
wget_commit=$pin
wget_version=$tag
wget_mirror="file://$mirror"
wget_primary_timeout=20
wget_mirror_timeout=30

reset_submodule() {
    git -C "$project" submodule deinit -f -- user/wget >/dev/null 2>&1 || true
    git -C "$project" config --remove-section submodule.user/wget \
        >/dev/null 2>&1 || true
    rm -rf "$project/user/wget" "$project/.git/modules"
}

log=$tmp/fallback.log
reset_submodule
init_wget 2>"$log" || fail "mirror fallback failed"
grep -q "primary unavailable" "$log" || fail "primary failure was not reported"
grep -Fq "trying $wget_mirror" "$log" || fail "mirror URL was not used"
[ "$(git -C "$project/user/wget" rev-parse HEAD)" = "$pin" ] ||
    fail "mirror checkout is not at the pin"

reset_submodule
wget_commit=$later
if init_wget 2>"$log"; then
    fail "pin mismatch was accepted"
fi
grep -q "pinned commit" "$log" || fail "pin mismatch was not reported"

reset_submodule
wget_commit=$pin
wget_mirror="file://$tmp/missing.git"
if init_wget 2>"$log"; then
    fail "unreachable mirror was accepted"
fi
grep -q "primary and mirror unreachable" "$log" ||
    fail "unreachable mirror was not reported"

echo "wget fallback check: ok"

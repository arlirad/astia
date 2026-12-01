#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
nano_path=$root/user/nano
nano_version=8.6
nano_url=https://ftp.gnu.org/gnu/nano/nano-8.6.tar.xz
nano_sha256=f7abfbf0eed5f573ab51bd77a458f32d82f9859c55e9689f819d96fe1437a619
openssh_version=V_9_9_P2
openssh_commit=d76b2675116617394cd355a3437b4963a562b64d
curl_commit=3163ec065643ba20709f190111f42c3e1fe95273
wget_version=v1.25.0
wget_commit=abb989138731341e5cfd285d272b24afb60fd1a9
wget_mirror=${ASTIA_WGET_MIRROR:-https://github.com/arlirad/wget.git}
wget_primary_timeout=${ASTIA_WGET_PRIMARY_TIMEOUT:-60}
wget_mirror_timeout=${ASTIA_WGET_MIRROR_TIMEOUT:-120}
cache=${ASTIA_USERSPACE_CACHE:-$root/build/userspace/cache}
archive=$cache/nano-$nano_version.tar.xz

fetch_pinned_mirror() {
    fetch_root=$1
    fetch_path=$2
    fetch_url=$3
    fetch_ref=$4
    fetch_commit=$5
    fetch_label=$6
    fetch_limit=$7

    echo "$fetch_label: primary unavailable; trying $fetch_url ($fetch_ref)" >&2
    git -C "$fetch_root" submodule deinit -f -- "$fetch_path" >/dev/null 2>&1 || true
    rm -rf "${fetch_root:?}/$fetch_path"

    if [ -n "$fetch_ref" ]; then
        if ! timeout "$fetch_limit" git -c advice.detachedHead=false clone \
            --quiet --depth 1 --branch "$fetch_ref" --single-branch \
            "$fetch_url" "$fetch_root/$fetch_path"; then
            return 1
        fi
    else
        if ! timeout "$fetch_limit" git clone --quiet --filter=blob:none \
            --depth 1 --no-checkout \
            "$fetch_url" "$fetch_root/$fetch_path"; then
            return 1
        fi
        if ! git -C "$fetch_root/$fetch_path" checkout --quiet --detach \
            "$fetch_commit"; then
            return 2
        fi
    fi

    fetch_actual=$(git -C "$fetch_root/$fetch_path" rev-parse HEAD)
    if [ "$fetch_actual" != "$fetch_commit" ]; then
        echo "$fetch_label: mirror checked out $fetch_actual, expected $fetch_commit" >&2
        return 2
    fi
}

init_wget() {
    if ! timeout "$wget_primary_timeout" git -C "$root" \
        submodule update --init --depth 1 --filter=blob:none user/wget; then
        echo "wget: primary endpoint unavailable after at most ${wget_primary_timeout}s" >&2
        wget_rc=0
        fetch_pinned_mirror "$root" user/wget "$wget_mirror" \
            "$wget_version" "$wget_commit" wget "$wget_mirror_timeout" \
            || wget_rc=$?
        if [ "$wget_rc" -eq 1 ]; then
            echo "wget: primary and mirror unreachable" >&2
            return 1
        fi
        if [ "$wget_rc" -ne 0 ]; then
            echo "wget: mirror did not provide the pinned commit" >&2
            return 1
        fi
    fi

    wget_actual=$(git -C "$root/user/wget" rev-parse HEAD 2>/dev/null || true)
    if [ "$wget_actual" != "$wget_commit" ]; then
        echo "wget: expected $wget_version ($wget_commit), found $wget_actual" >&2
        return 1
    fi
}

init_userspace() {
    git -C "$root" submodule update --init --recursive \
        --depth 1 --filter=blob:none user/zsh
    git -C "$root" submodule update --init --recursive \
        --depth 1 --filter=blob:none user/gnulib
    git -C "$root" submodule update --init --recursive \
        --depth 1 --filter=blob:none user/ncurses
    git -C "$root" submodule update --init --recursive \
        --depth 1 --filter=blob:none user/openssh
    openssh_actual=$(git -C "$root/user/openssh" rev-parse HEAD)
    if [ "$openssh_actual" != "$openssh_commit" ]; then
        echo "openssh: expected $openssh_version ($openssh_commit), found $openssh_actual" >&2
        exit 1
    fi

    git -C "$root" submodule update --init \
        --depth 1 --filter=blob:none user/curl
    curl_actual=$(git -C "$root/user/curl" rev-parse HEAD)
    if [ "$curl_actual" != "$curl_commit" ]; then
        echo "curl: expected curl-8_23_0 ($curl_commit), found $curl_actual" >&2
        exit 1
    fi

    init_wget

    if timeout 45 git -C "$root" submodule update --init \
       --depth 1 --filter=blob:none user/nano &&
       { test -x "$nano_path/autogen.sh" || test -x "$nano_path/configure"; }; then
        exit 0
    fi

    echo "nano submodule unavailable; using the pinned GNU archive fallback" >&2
    git -C "$root" submodule deinit -f -- user/nano >/dev/null 2>&1 || true
    mkdir -p "$cache"
    if [ ! -f "$archive" ]; then
        temporary=$archive.$$
        trap 'rm -f "$temporary"' EXIT HUP INT TERM
        if command -v curl >/dev/null 2>&1; then
            curl -fsSL --retry 2 "$nano_url" -o "$temporary"
        elif command -v wget >/dev/null 2>&1; then
            wget -q "$nano_url" -O "$temporary"
        else
            echo "nano: curl or wget is required to fetch $nano_url" >&2
            exit 1
        fi
        mv "$temporary" "$archive"
        trap - EXIT HUP INT TERM
    fi

    actual=$(sha256sum "$archive" | awk '{print $1}')
    if [ "$actual" != "$nano_sha256" ]; then
        echo "nano: checksum mismatch for $archive" >&2
        exit 1
    fi

    staging=$cache/nano-$nano_version-source
    rm -rf "$staging" "$nano_path"
    mkdir -p "$staging"
    tar -xf "$archive" -C "$staging" --strip-components=1
    mkdir -p "$(dirname -- "$nano_path")"
    mv "$staging" "$nano_path"
    test -x "$nano_path/configure"
}

# The components belong to the tree itself and are needed even for a libc-only
# build; the user/* upstream mirrors below are optional consumers.  The helper
# is skipped when this file is sourced from a fixture repository that only
# exercises the mirror logic.
if [ -x "$root/toolchain/init-submodules.sh" ]; then
    "$root/toolchain/init-submodules.sh"
fi

case "${ASTIA_INIT_USERSAPCE_LIB_ONLY:-0}" in
    1) ;;
    *) init_userspace ;;
esac

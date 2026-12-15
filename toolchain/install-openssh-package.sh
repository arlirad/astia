#!/bin/sh
# Install the published OpenSSH package (and the loader it needs) into a throw-
# away root, then stage the files the initrd packer expects: the binaries under
# output/, sshd_config under etc/, and the runtime under lib/.
#
# Set OPENSSH_PACKAGE_ROOT to consume an already installed root instead of
# fetching from the repository.
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=${OPENSSH_BUILD:?}
package_root=${OPENSSH_PACKAGE_ROOT:-}

if [ -z "$package_root" ]; then
    pkg=${ASTIA_PKG_HOST:-${1:-}}
    if [ -z "$pkg" ] || [ ! -x "$pkg" ]; then
        echo "openssh: pkg_host is required to install the package" >&2
        echo "openssh: set ASTIA_PKG_HOST, build the pkg_host target, or" >&2
        echo "openssh: point OPENSSH_PACKAGE_ROOT at an installed root; skipping" >&2
        exit 77
    fi

    repo=${ASTIA_PKG_REPO:-https://raw.githubusercontent.com/arlirad/astia-packages/refs/heads/main/}
    package_root=$build/pkg-root
    rm -rf "$package_root"
    mkdir -p "$package_root"
    "$pkg" --root "$package_root" --arch x86_64 -s --repo "$repo"
    for package in openssh ld zsh; do
        "$pkg" --root "$package_root" -i "$package" || {
            echo "openssh: cannot install package $package from $repo" >&2
            exit 1
        }
    done
fi

for binary in bin/ssh bin/ssh-keygen bin/zsh sbin/sshd libexec/sshd-session; do
    test -f "$package_root/$binary" || {
        echo "openssh: package is missing $binary" >&2
        exit 1
    }
done
for runtime in lib/libc.so lib/ld.astia.so; do
    test -f "$package_root/$runtime" || {
        echo "openssh: package root is missing $runtime" >&2
        exit 1
    }
done
test -f "$package_root/etc/ssh/sshd_config" || {
    echo "openssh: package is missing etc/ssh/sshd_config" >&2
    exit 1
}

mkdir -p "$build/output" "$build/etc" "$build/lib" "$build/bin"

# The test fixtures compile against the same libc the package was built with,
# so stage the package headers and libraries as the local sysroot.
rm -rf "$build/sysroot"
mkdir -p "$build/sysroot"
cp -a "$package_root/lib" "$build/sysroot/lib"
# The shell and sshd may link more than libc (zsh pulls ncurses/terminfo and
# libm), so stage every shared library the installed packages provide.
for library in "$package_root"/lib/*.so*; do
    test -e "$library" || continue
    cp -a "$library" "$build/lib/"
done

cp "$package_root/bin/ssh" "$build/output/ssh"
cp "$package_root/bin/ssh-keygen" "$build/output/ssh-keygen"
cp "$package_root/sbin/sshd" "$build/output/sshd"
cp "$package_root/libexec/sshd-session" "$build/output/sshd-session"
cp "$package_root/etc/ssh/sshd_config" "$build/etc/sshd_config"
cp "$package_root/bin/zsh" "$build/bin/zsh"
chmod 0755 "$build/output/ssh" "$build/output/ssh-keygen" \
    "$build/output/sshd" "$build/output/sshd-session" "$build/bin/zsh"

printf 'openssh: staged %s\n' "$build/output"

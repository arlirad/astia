#!/bin/sh
set -eu

# Install the public root CA bundle used by TLS clients.
#
# The bundle is the Mozilla CA extraction published by the curl project.  A
# dated file is pinned by SHA-256 so a build cannot silently pick up a
# different trust store; update both values together when refreshing it.
# The download is cached, so repeated image builds do not need the network.

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
version=2026-11-05
sha256=427c064216761a1e72a8b30f0d954d08cb6e4435a82091fb865afd20c8497285
url=${ASTIA_CA_BUNDLE_URL:-https://curl.se/ca/cacert-$version.pem}
cache=${ASTIA_USERSPACE_CACHE:-$root/build/userspace/cache}
output=${1:-$root/build/ca-certificates/ca-certificates.crt}
cached=$cache/cacert-$version.pem

for command in sha256sum install mkdir mv rm; do
    command -v "$command" >/dev/null 2>&1 || {
        echo "ca-certificates: required command not found: $command" >&2
        exit 1
    }
done

verify() {
    printf '%s  %s\n' "$sha256" "$1" | sha256sum -c --status 2>/dev/null
}

fetch() {
    if command -v curl >/dev/null 2>&1; then
        curl -fsSL --max-time 60 "$url" -o "$1"
    elif command -v wget >/dev/null 2>&1; then
        wget -q -T 60 -O "$1" "$url"
    else
        echo "ca-certificates: curl or wget is required to fetch $url" >&2
        return 1
    fi
}

mkdir -p "$cache" "$(dirname -- "$output")"

if [ ! -f "$cached" ] || ! verify "$cached"; then
    temporary=$cached.$$
    trap 'rm -f "$temporary"' EXIT INT TERM

    fetch "$temporary" || {
        echo "ca-certificates: download failed: $url" >&2
        exit 1
    }
    verify "$temporary" || {
        echo "ca-certificates: checksum mismatch for $url" >&2
        exit 1
    }
    mv -f "$temporary" "$cached"
    trap - EXIT INT TERM
fi

if [ "$cached" != "$output" ]; then
    install -m 0644 "$cached" "$output"
fi

# OpenSSL's default verify paths are <openssldir>/cert.pem and <openssldir>/certs,
# and the images point openssldir at /etc/ssl.  Keep cert.pem beside the bundle
# so every OpenSSL client (wget, for one) finds the trust store without its own
# CA configuration.
case "$output" in
    */ssl/certs/ca-certificates.crt)
        install -m 0644 "$cached" "${output%/certs/ca-certificates.crt}/cert.pem"
        ;;
esac

echo "ca-certificates: installed $output (Mozilla bundle $version)"

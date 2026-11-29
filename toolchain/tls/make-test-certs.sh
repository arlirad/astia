#!/bin/sh
set -eu

# Create the throwaway PKI used by toolchain/tls/run-curl-https.sh.
#
# Astia boots with a fixed epoch (2026-01-01) instead of a wall clock, so the
# certificates must not start "now": both the CA and the server certificate
# are issued with an explicit 2025-01-01 .. 2035-01-01 validity window.  The
# wrong CA only has to be a different trust anchor, so its validity does not
# matter.
#
# openssl(1) is used instead of a Python cryptography dependency because that
# is what the CI images provide.

if [ "$#" -ne 1 ]; then
    echo "usage: $0 OUTPUT_DIR" >&2
    exit 2
fi

output=$1
openssl=${OPENSSL:-openssl}
startdate=${TLS_CERT_START:-20250101000000Z}
enddate=${TLS_CERT_END:-20350101000000Z}

command -v "$openssl" >/dev/null 2>&1 || {
    echo "tls: openssl is required to generate the test certificates" >&2
    exit 1
}

rm -rf "$output"
mkdir -p "$output/ca" "$output/wrong" "$output/server"

# A private CA with an explicit validity window.  `openssl ca` is used for
# -selfsign because `openssl req -x509` always starts validity at "now".
make_ca() {
    dir=$1
    name=$2

    mkdir -p "$dir/newcerts"
    : >"$dir/index.txt"
    printf '1000\n' >"$dir/serial"
    cat >"$dir/ca.cnf" <<EOF
[ ca ]
default_ca = CA_default

[ CA_default ]
dir = $dir
database = $dir/index.txt
serial = $dir/serial
new_certs_dir = $dir/newcerts
certificate = $dir/ca.pem
private_key = $dir/ca.key
default_md = sha256
policy = policy_any
x509_extensions = v3_ca
copy_extensions = none

[ policy_any ]
commonName = supplied

[ v3_ca ]
basicConstraints = critical,CA:true
keyUsage = critical,keyCertSign,cRLSign
subjectKeyIdentifier = hash
EOF

    "$openssl" genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 \
        -out "$dir/ca.key" 2>/dev/null
    "$openssl" req -new -key "$dir/ca.key" -subj "/CN=$name" \
        -out "$dir/ca.csr"
    "$openssl" ca -batch -config "$dir/ca.cnf" -selfsign \
        -keyfile "$dir/ca.key" -in "$dir/ca.csr" -out "$dir/ca.pem" \
        -startdate "$startdate" -enddate "$enddate" -extensions v3_ca \
        >/dev/null 2>&1
}

make_ca "$output/ca" "Astia TLS test CA"
make_ca "$output/wrong" "Astia TLS wrong CA"

install -m 0644 "$output/ca/ca.pem" "$output/test-ca.pem"
install -m 0644 "$output/wrong/ca.pem" "$output/wrong-ca.pem"

server=$output/server
"$openssl" genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 \
    -out "$server/server.key" 2>/dev/null
"$openssl" req -new -key "$server/server.key" -subj "/CN=astia-tls-test" \
    -out "$server/server.csr"
cat >"$server/server.ext" <<'EOF'
basicConstraints = critical,CA:false
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = IP:10.0.2.2,IP:127.0.0.1,DNS:localhost
EOF
"$openssl" ca -batch -config "$output/ca/ca.cnf" \
    -cert "$output/ca/ca.pem" -keyfile "$output/ca/ca.key" \
    -in "$server/server.csr" -out "$server/server.pem" \
    -startdate "$startdate" -enddate "$enddate" \
    -extfile "$server/server.ext" >/dev/null 2>&1

install -m 0644 "$server/server.pem" "$output/server.pem"
install -m 0600 "$server/server.key" "$output/server-key.pem"

echo "tls: wrote test certificates to $output"

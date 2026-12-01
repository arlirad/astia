#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build=${CURL_BUILD:-$root/build/user/curl}
source=${CURL_SOURCE:-$root/user/curl}
sysroot=${ASTIA_SYSROOT:-$build/sysroot}
crt0=${ASTIA_CRT0:-$build/astia/image/crt0.o}
clang=${CLANG:-clang}
target=${ASTIA_TARGET:-x86_64-unknown-elf}
jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1)}
curl_version=8.23.0
clang_path=$(command -v "$clang")

source=$(CDPATH= cd -- "$source" && pwd)

if ! grep -q "LIBCURL_VERSION \"$curl_version" "$source/include/curl/curlver.h"; then
    echo "curl: source is not curl $curl_version" >&2
    exit 1
fi

source_revision=$(
    if git -C "$source" rev-parse --git-dir >/dev/null 2>&1; then
        {
            git -C "$source" rev-parse HEAD
            git -C "$source" diff HEAD --no-ext-diff --binary
            git -C "$source" ls-files --others --exclude-standard |
                while IFS= read -r source_file; do
                    sha256sum "$source/$source_file"
                done
        } | sha256sum | awk '{print $1}'
    else
        find "$source" -type f -not -path "$source/.git/*" \
            -exec sha256sum {} + | sort | sha256sum | awk '{print $1}'
    fi
)

needs_bootstrap() {
    tree=$1
    [ -x "$tree/configure" ] || return 0
    [ -n "$(find "$tree" -maxdepth 2 -newer "$tree/configure" \
        \( -name configure.ac -o -name aclocal.m4 -o \
        \( -name '*.m4' -path '*/m4/*' \) \) -print -quit)" ]
}

if needs_bootstrap "$source"; then
    boot=$build/source
    stamp=$boot/.astia-source-revision
    if [ ! -f "$stamp" ] || [ "$(cat "$stamp")" != "$source_revision" ] ||
        needs_bootstrap "$boot"; then
        command -v autoreconf >/dev/null 2>&1 || {
            echo "curl: autoreconf is required to bootstrap the git checkout" >&2
            exit 1
        }
        rm -rf "$boot"
        mkdir -p "$boot"
        (cd "$source" && tar --exclude=.git -cf - .) | tar -C "$boot" -xf -
        printf '/* built-in manual disabled */\n#include "tool_setup.h"\n' \
            >"$boot/src/tool_hugehelp.c"
        (cd "$boot" && autoreconf -fi)
        for generated in aclocal.m4 config.h.in Makefile.in; do
            if [ -e "$boot/$generated" ]; then
                touch "$boot/$generated"
            fi
        done
        touch "$boot/configure"
        printf '%s\n' "$source_revision" >"$stamp"
    fi
    source=$boot
fi

if [ ! -f "$sysroot/lib/libastia_libc.a" ]; then
    ASTIA_CROSS_BUILD="$build/astia" ASTIA_SYSROOT="$sysroot" CLANG="$clang" \
        "$root/toolchain/build-init-libc.sh"
fi
if [ ! -f "$crt0" ]; then
    echo "curl: Astia startup object missing: $crt0" >&2
    exit 1
fi

MBEDTLS_BUILD="$build/mbedtls" ASTIA_SYSROOT="$sysroot" \
    MBEDTLS_INSTALL="$sysroot" CLANG="$clang" \
    "$root/toolchain/build-mbedtls.sh"

# The curl tool links mbedTLS statically: the HTTPS smoke guest then needs no
# TLS shared objects at all.  A prefix holding only the archives makes the
# linker choose them over the dynamic copies in the sysroot.
mbedtls_static=$build/mbedtls-static
rm -rf "$mbedtls_static"
mkdir -p "$mbedtls_static/lib" "$mbedtls_static/include"
cp -R "$sysroot/include/mbedtls" "$mbedtls_static/include/mbedtls"
if [ -d "$sysroot/include/psa" ]; then
    cp -R "$sysroot/include/psa" "$mbedtls_static/include/psa"
fi
for library in libmbedtls.a libmbedx509.a libmbedcrypto.a; do
    if [ ! -f "$sysroot/lib/$library" ]; then
        echo "curl: sysroot is missing $library" >&2
        exit 1
    fi
    cp "$sysroot/lib/$library" "$mbedtls_static/lib/$library"
done

resource_dir=$("$clang" --target="$target" -print-resource-dir)
builtins=$(find "$resource_dir" -name "libclang_rt.builtins-x86_64.a" -print -quit)
if [ -z "$builtins" ]; then
    echo "curl: clang compiler builtins not found" >&2
    exit 1
fi

mkdir -p "$build/astia" "$build/output"
config_compat_dir=${TMPDIR:-/tmp}/astia-curl-config-$(printf '%s' "$build" |
    sha256sum | awk '{print $1}')
mkdir -p "$config_compat_dir"
ln -sfn "$sysroot" "$config_compat_dir/sysroot"
ln -sfn "$source" "$config_compat_dir/source"
ln -sfn "$root/toolchain/astia-ports" "$config_compat_dir/astia-ports"
ln -sfn "$crt0" "$config_compat_dir/crt0.o"
ln -sfn "$builtins" "$config_compat_dir/libclang_rt.builtins.a"
ln -sfn "$sysroot/lib/libastia_libc.a" "$config_compat_dir/libastia_libc.a"
ln -sfn "$sysroot/lib/libc.so" "$config_compat_dir/libc.so"
for stub in resolv nsl dl pthread rt; do
    ar rcs "$config_compat_dir/lib$stub.a"
done

cat >"$build/astia-cc" <<EOF
#!/bin/sh
link=1
for argument in "\$@"; do
    case "\$argument" in
        -c|-E|-S|-M|-MM) link=0 ;;
    esac
done
if [ "\$link" -eq 1 ]; then
    exec $clang --target=$target -D__linux__ -D_POSIX_C_SOURCE=200809L -ffreestanding -fno-builtin -fPIE -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone -nostdinc -isystem "$resource_dir/include" -isystem "$config_compat_dir/sysroot/include" -include "$config_compat_dir/astia-ports/errno-macros.h" "\$@" "$config_compat_dir/crt0.o" "$builtins" "$sysroot/lib/libc.so"
else
    exec $clang --target=$target -D__linux__ -D_POSIX_C_SOURCE=200809L -ffreestanding -fno-builtin -fPIE -fno-stack-protector -fno-asynchronous-unwind-tables -mno-red-zone -nostdinc -isystem "$resource_dir/include" -isystem "$config_compat_dir/sysroot/include" -include "$config_compat_dir/astia-ports/errno-macros.h" "\$@"
fi
EOF

chmod +x "$build/astia-cc"
compiler_launcher=${TMPDIR:-/tmp}/astia-curl-cc-$(printf '%s' "$build" |
    sha256sum | awk '{print $1}')
ln -sfn "$build/astia-cc" "$compiler_launcher"

cat >"$build/config.site" <<'EOF'
# Astia supplies the freestanding libc/kernel ABI.  These answers replace
# configure's host-run probes with explicit cross-build results.
ac_cv_c_bigendian=no
ac_cv_sizeof_int=4
ac_cv_sizeof_long=8
ac_cv_sizeof_off_t=8
ac_cv_sizeof_short=2
ac_cv_sizeof_size_t=8
ac_cv_sizeof_time_t=8
ac_cv_sizeof_voidp=8
ac_cv_sizeof_long_long=8
ac_cv_func_clock_gettime=yes
ac_cv_func_fchmod=yes
ac_cv_func_fchown=yes
ac_cv_func_fork=yes
ac_cv_func_getaddrinfo=yes
ac_cv_func_getnameinfo=yes
ac_cv_func_gettimeofday=yes
ac_cv_func_gai_strerror=yes
ac_cv_func_inet_ntop=yes
ac_cv_func_inet_pton=yes
ac_cv_func_lchown=yes
ac_cv_func_realpath=yes
ac_cv_func_sigaction=yes
ac_cv_func_siginterrupt=yes
ac_cv_func_snprintf=yes
ac_cv_func_strtoll=yes
ac_cv_func_strtoull=yes
ac_cv_func_utimes=yes
ac_cv_func_vsnprintf=yes
ac_cv_header_zlib_h=no
EOF

cd "$build"
toolchain_revision=$(
    {
        sha256sum "$root/toolchain/build-curl.sh" \
            "$root/toolchain/build-mbedtls.sh" \
            "$root/toolchain/build-init-libc.sh" \
            "$root/toolchain/astia-x86_64-clang.cmake" "$clang_path"
        "$clang" --version
    } | sha256sum | awk '{print $1}'
)
script_revision=$(sha256sum "$root/toolchain/build-curl.sh" | awk '{print $1}')
config_key=$(printf '%s\n' "$source" "$source_revision" "$toolchain_revision" \
    "$sysroot" "$crt0" "$builtins" "$compiler_launcher" "$config_compat_dir" \
    "$script_revision" | sha256sum | awk '{print $1}')
if [ ! -f "$build/Makefile" ] || [ ! -f "$build/.astia-config-key" ] ||
    [ "$(cat "$build/.astia-config-key")" != "$config_key" ]; then
    CONFIG_SITE="$build/config.site" PKG_CONFIG=/bin/false \
        "$source/configure" \
        --host="$target" --build=x86_64-pc-linux-gnu \
        --disable-shared --enable-static \
        --disable-ldap --disable-ldaps --disable-rtsp --disable-dict \
        --disable-telnet --disable-tftp --disable-pop3 --disable-imap \
        --disable-smtp --disable-gopher --disable-mqtt --disable-manual \
        --disable-threaded-resolver --disable-ipv6 --disable-alt-svc \
        --disable-hsts --disable-aws-sigv4 \
        --with-mbedtls="$mbedtls_static" --without-libidn2 --without-brotli --without-zstd \
        --without-nghttp2 --without-libpsl \
        --with-ca-bundle=/etc/ssl/certs/ca-certificates.crt \
        CC="$compiler_launcher" \
        CPPFLAGS="-I$config_compat_dir/sysroot/include" \
        CFLAGS='-O2 -fPIC -ftls-model=initial-exec -fvisibility=default' \
        LIBS="" \
        LDFLAGS="-nostdlib -Wl,-Bdynamic -Wl,-pie -Wl,-e,_start -Wl,--dynamic-linker=/lib/ld.astia.so -Wl,-rpath-link,$sysroot/lib -L$mbedtls_static/lib -L$sysroot/lib -L$config_compat_dir"
    printf '%s\n' "$config_key" >"$build/.astia-config-key"

    # Automake objects do not depend on CFLAGS, so a flag change (PIC,
    # visibility, TLS model) must discard them explicitly or the archive keeps
    # the old ABI assumptions.
    make clean >/dev/null 2>&1 || true
fi

if [ -e "$sysroot/lib/libc.so" ] && [ -e "$build/src/curl" ] &&
    [ "$sysroot/lib/libc.so" -nt "$build/src/curl" ]; then
    rm -f "$build/src/curl" "$build/output/curl"
fi

make -j "$jobs"
mkdir -p "$build/output"
if [ ! -e "$build/output/curl" ] || ! cmp -s "$build/src/curl" "$build/output/curl"; then
    cp "$build/src/curl" "$build/output/curl"
fi
file "$build/output/curl"
if command -v readelf >/dev/null 2>&1; then
    readelf -d "$build/output/curl" | grep -q 'NEEDED.*libc\.so' || {
        echo "curl is not linked against libc.so" >&2
        exit 1
    }
fi

# Shared libcurl for native consumers (pkg).  The archive objects are compiled
# with -fPIC, so the same objects link into a DSO; mbedTLS stays a shared
# dependency resolved from /lib, and libc symbols are left to the loader.
"$clang" --target="$target" -nostdlib -Wl,-shared -Wl,-soname,libcurl.so \
    -o "$build/libcurl.so" \
    -Wl,--whole-archive "$build/lib/.libs/libcurl.a" -Wl,--no-whole-archive \
    -Wl,-Bdynamic "$sysroot/lib/libmbedtls.so" \
    "$sysroot/lib/libmbedx509.so" "$sysroot/lib/libmbedcrypto.so" "$builtins"
install -m 0755 "$build/libcurl.so" "$sysroot/lib/libcurl.so"
rm -rf "$sysroot/include/curl"
cp -R "$build/source/include/curl" "$sysroot/include/curl"

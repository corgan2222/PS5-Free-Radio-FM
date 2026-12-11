#!/usr/bin/env bash
# Sets up the PS5 Payload SDK with what the radio links from it: mbedTLS and libcurl in its target folder.
#
#   PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk .github/scripts/setup-sdk.sh
#
# Needs clang-18, lld-18, make, wget, unzip and xz-utils, and write access to the parent of PS5_PAYLOAD_SDK.
# The SDK comes from its public release (github.com/ps5-payload-dev/sdk), mbedTLS and curl from their own release
# archives, each at a fixed version. curl is built with DNS over HTTPS (its default), which the player uses.
set -euo pipefail

SDK_VERSION="${SDK_VERSION:-v0.50}"
MBEDTLS_VERSION="${MBEDTLS_VERSION:-3.6.0}"
CURL_VERSION="${CURL_VERSION:-8.18.0}"
SDK="${PS5_PAYLOAD_SDK:?set PS5_PAYLOAD_SDK}"

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"

echo "== PS5 Payload SDK $SDK_VERSION"
wget -q "https://github.com/ps5-payload-dev/sdk/releases/download/$SDK_VERSION/ps5-payload-sdk.zip"
unzip -q ps5-payload-sdk.zip -d "$(dirname "$SDK")"
test -x "$SDK/bin/prospero-clang" || { echo "the SDK archive did not unpack to $SDK"; exit 1; }
export PATH="$SDK/bin:$PATH"

echo "== mbedTLS $MBEDTLS_VERSION"
wget -q -O mbedtls.tar.gz "https://github.com/Mbed-TLS/mbedtls/archive/refs/tags/v$MBEDTLS_VERSION.tar.gz"
tar xf mbedtls.tar.gz
(cd "mbedtls-$MBEDTLS_VERSION" && make CC=prospero-clang AR=prospero-ar RANLIB=prospero-ranlib CFLAGS="-Os" lib -j"$(nproc)" > /dev/null)
mkdir -p "$SDK/target/include" "$SDK/target/lib"
cp -R "mbedtls-$MBEDTLS_VERSION/include/mbedtls" "mbedtls-$MBEDTLS_VERSION/include/psa" "$SDK/target/include/"
cp "mbedtls-$MBEDTLS_VERSION"/library/lib{mbedtls,mbedx509,mbedcrypto}.a "$SDK/target/lib/"

echo "== curl $CURL_VERSION"
wget -q -O curl.tar.xz "https://curl.se/download/curl-$CURL_VERSION.tar.xz"
tar xf curl.tar.xz
cd "curl-$CURL_VERSION"
CC=prospero-clang AR=prospero-ar NM=prospero-nm RANLIB=prospero-ranlib ./configure --quiet \
    --prefix="$SDK/target" --host=x86_64-pc-freebsd --enable-static --disable-shared \
    --with-mbedtls="$SDK/target" --without-openssl --without-libpsl --disable-docs \
    --disable-ftp --disable-ldap --disable-ldaps --disable-rtsp --disable-proxy --disable-dict --disable-telnet \
    --disable-tftp --disable-pop3 --disable-imap --disable-smb --disable-smtp --disable-gopher --disable-mqtt
make -C lib -j"$(nproc)" > /dev/null
make -C lib install > /dev/null
make -C include install > /dev/null
test -f "$SDK/target/lib/libcurl.a"
echo "== SDK ready in $SDK"

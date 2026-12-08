#!/bin/sh
# Builds the host check of the stream path (ASan + UBSan) as /tmp/st. Run from the repository root, in a Linux
# container with clang and libcurl headers (Debian: libcurl4-openssl-dev).
set -e
F='-DHAVE_INTTYPES_H=1 -DHAVE_MEMCPY=1 -DHAVE_STRING_H=1 -DHAVE_STRINGS_H=1 -DHAVE_LRINTF=1 -DPACKAGE_VERSION="2.11.4"'
I='-Isrc/third_party/faad2/include -Isrc/third_party/faad2/libfaad'
mkdir -p /tmp/faad
for f in src/third_party/faad2/libfaad/*.c; do
    o=/tmp/faad/$(basename "$f").o
    [ -f "$o" ] || clang -O1 -w $F $I -c "$f" -o "$o"
done
clang -Wall -Wextra -Wno-unused-parameter -g -O1 -fsanitize=address,undefined $F $I \
    -DSC_CACHE='"/tmp/sc_client_id.txt"' -DVR_DOH_URL='""' -Isrc/player -o /tmp/st \
    tests/stream_test.c src/player/stream.c src/player/soundcloud.c src/player/hls_aac.c /tmp/faad/*.o \
    -lcurl -lpthread -lm

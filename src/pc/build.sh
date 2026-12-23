#!/bin/sh
# Builds build/pc/FreeRadioFM.asi (MSYS2's mingw-w64 gcc, python) and, with "test", runs tests/pc_plugin_test.c on it.
set -e
cd "$(dirname "$0")/../.."
CC=${CC:-gcc}
O=${OUT:-build/pc}                      # OUT=build/pcside: a copy with ports of its own, to test beside the running game
[ "$O" = build/pc ] || CC="$CC -DRADIO_WEB_PORT=9280 -DRADIO_CTL_PORT=9281 -DRADIO_LOCK_PORT=9282"
S=src/third_party
LIBS="-lwinhttp -liphlpapi -loleaut32 -lws2_32 -lwinmm -lole32 -lshell32 -luuid -lpthread"
mkdir -p $O/smb2 $O/faad2 $O/obj $O/tmp
export TMPDIR="$PWD/$O/tmp"
WIN="-O2 -D_WIN32_WINNT=0x0A00 -D_CRT_RAND_S -D__USE_MINGW_ANSI_STDIO=1 -D_POSIX_THREAD_SAFE_FUNCTIONS"
FLAGS="$WIN -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-attributes -Wno-format-truncation"
INC="-include src/pc/compat/posix.h -Isrc/pc/compat -Isrc/player -I$S -I$O -I$S/libsmb2/include -I$S/libsmb2/include/smb2 -I$S/faad2/include"
if [ ! -f $O/faad2/.done ]; then
    for f in $S/faad2/libfaad/*.c; do
        $CC -O2 -w -DHAVE_INTTYPES_H=1 -DHAVE_MEMCPY=1 -DHAVE_STRING_H=1 -DHAVE_STRINGS_H=1 -DHAVE_LRINTF=1 \
            '-DPACKAGE_VERSION="2.11.4"' -I$S/faad2/include -I$S/faad2/libfaad -c "$f" -o "$O/faad2/$(basename "$f" .c).o" &
    done
    wait
    touch $O/faad2/.done
fi
if [ ! -f $O/smb2/.done ]; then
    for f in $S/libsmb2/lib/*.c; do
        $CC $WIN -w -include src/pc/compat/smb2.h -DHAVE_STDINT_H -DHAVE_STDIO_H -DHAVE_STDLIB_H -DHAVE_STRING_H -DHAVE_TIME_H -DHAVE_SYS_TYPES_H \
            -DHAVE_SYS_STAT_H -DHAVE_FCNTL_H -DHAVE_ERRNO_H -DHAVE_LINGER '-D_U_=' -I$S/libsmb2/include -I$S/libsmb2/include/smb2 \
            -I$S/libsmb2/lib -c "$f" -o "$O/smb2/$(basename "$f" .c).o" &
    done
    wait
    [ "$(ls $O/smb2/*.o | wc -l)" = "$(ls $S/libsmb2/lib/*.c | wc -l)" ]
    touch $O/smb2/.done
fi
python tools/pc_page.py web/index.html $O/index.html
python tools/embed.py $O/index.html $O/index_html.h g_index_html
python tools/embed.py assets/Roboto-Medium.ttf $O/roboto_ttf.h g_roboto_ttf
rm -f $O/obj/*.o
$CC $FLAGS $INC -DRADIO_ONE -Dmain=player_main -c src/vip/player.c -o $O/obj/player.o &
$CC $FLAGS $INC -DRADIO_ONE -Dmain=menu_main -c src/menu/menu.c -o $O/obj/menu.o &
for f in src/vip/picture.c src/vip/directory.c src/player/audio_stream.c src/player/as_core.c src/player/resampler.c src/player/fx.c \
         src/player/soundcloud.c src/player/hls_aac.c src/player/fmp4.c src/player/web.c src/player/netfs.c src/player/jellyfin.c \
         src/player/dlna.c src/pc/posix.c src/pc/system.c src/pc/notice.c src/pc/phone.c src/pc/ingame.c src/pc/plugin.c src/pc/game.c src/pc/icon.c src/pc/phone_tile.c src/pc/phone_screen.c src/pc/curl_winhttp.c \
         src/third_party/minhook/src/buffer.c src/third_party/minhook/src/hook.c src/third_party/minhook/src/trampoline.c src/third_party/minhook/src/hde/hde64.c; do
    $CC $FLAGS $INC -DRADIO_ONE -c $f -o $O/obj/$(basename $f .c).o &
done
wait
[ "$(ls $O/obj/*.o | wc -l)" = 30 ]
$CC -shared -static -s -o $O/new.asi $O/obj/*.o $O/faad2/*.o $O/smb2/*.o $LIBS
mv -f $O/new.asi $O/FreeRadioFM.asi
echo "built $O/FreeRadioFM.asi"
# A copy for the runner, where the radio is installed already: its loader passes over a link.
[ "$O" = build/pc ] && P=$(cygpath -u "${LOCALAPPDATA:-/nowhere}" 2>/dev/null)/vodka/plugins/FreeRadioFM.asi
if [ -n "$P" ] && { [ -e "$P" ] || [ -L "$P" ]; }; then
    if [ "$1" != live ] && tasklist | grep -qiE '^(vodka\.exe|game_scarlett)'; then echo "the game runs: $P stays as it is, build again afterwards, or with 'live'"
    elif [ "$1" = live ] && [ ! -L "$P" ]; then
        # into the running game: the loader takes the new file with [vise] enable_plugin_watch=true in vise.ini, else it holds the old one
        # it looks many times a second: the file comes whole, by its name
        if (: >> "$P") 2>/dev/null && cp $O/FreeRadioFM.asi "$P.new" && mv -f "$P.new" "$P"; then echo "copied to $P, the loader changes to it"; else echo "the loader holds $P: enable_plugin_watch is off"; exit 1; fi
    else rm -f "$P"; cp $O/FreeRadioFM.asi "$P"; echo "copied to $P"; fi
fi
if [ "$1" = menu ]; then    # the menu alone, tests/pc_menu_test.c
    mkdir -p $O/t
    $CC $FLAGS $INC -DRADIO_ONE -DCTL=$([ "$O" = build/pc ] && echo 9181 || echo 9281) -static -o $O/menu_test.exe tests/pc_menu_test.c $(ls $O/obj/*.o | grep -v -e /ingame.o -e /plugin.o) $O/faad2/*.o $O/smb2/*.o $LIBS
    exec $O/menu_test.exe $2
fi
if [ "$1" = reload ]; then  # one build after the other in one process, tests/pc_reload_test.c
    [ "$O" = build/pc ] || FLAGS="$FLAGS -DOUT=\"$O\" -DWEB=9280"
    $CC $FLAGS -o $O/reload_test.exe tests/pc_reload_test.c -lws2_32
    exec $O/reload_test.exe
fi
[ "$1" = test ] || exit 0
$CC $FLAGS "-DOUT=\"$O\"" -o $O/plugin_test.exe tests/pc_plugin_test.c
rm -rf $O/home $O/stop
$O/plugin_test.exe "$2"

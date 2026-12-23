# The radio's PS5 payloads and its host tests.
#
#   make            the two payloads for development and the single-file release (needs PS5_PAYLOAD_SDK)
#   make one        only the release, gta6-free-radio-fm.elf: player and menu in one process, the web page built in
#   make test       the host tests (clang or cc, python3, objdump)
#   make preview    the menu's host preview: build/menu-preview <covers dir> out.ppm
#   make clean
#
# The generated cave headers (src/menu/rm_cave.h, src/vip/*_cave.h) are checked in; their scripts sit beside the caves.

SDK     ?= $(PS5_PAYLOAD_SDK)
CC      := $(SDK)/bin/prospero-clang
CFLAGS  := -target x86_64-sie-ps5 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function
HOSTCC  ?= $(shell command -v clang 2>/dev/null || echo cc)
HOSTCFLAGS := -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -fsanitize=address,undefined
PYTHON  ?= python3

PLAYER  := gta6-free-radio-fm-player.elf
MENU    := gta6-free-radio-fm-menu.elf
ONE     := gta6-free-radio-fm.elf
FONT_H  := build/roboto_ttf.h
PAGE_H  := build/index_html.h

.PHONY: all one test preview clean
all: $(PLAYER) $(MENU) $(ONE)
one: $(ONE)

# libcurl with mbedTLS from the SDK; the CA roots come from src/player/cacert_pem.h
NET_LIBS := -I$(SDK)/target/include $(SDK)/target/lib/libcurl.a $(SDK)/target/lib/libmbedtls.a \
            $(SDK)/target/lib/libmbedx509.a $(SDK)/target/lib/libmbedcrypto.a -lSceNet

# FAAD2 (GPL-2.0-or-later) decodes SoundCloud's AAC streams
FAAD_DIR   := src/third_party/faad2
FAAD_SRCS  := $(wildcard $(FAAD_DIR)/libfaad/*.c)
FAAD_FLAGS := -w -DHAVE_INTTYPES_H=1 -DHAVE_MEMCPY=1 -DHAVE_STRING_H=1 -DHAVE_STRINGS_H=1 -DHAVE_LRINTF=1 \
              -DPACKAGE_VERSION='"2.11.4"' -I$(FAAD_DIR)/include -I$(FAAD_DIR)/libfaad

# libsmb2 (LGPL-2.1) for music on SMB shares, built once into objects
SMB_DIR  := src/third_party/libsmb2
SMB_INC  := -I$(SMB_DIR)/include -I$(SMB_DIR)/include/smb2
SMB_SRCS := $(wildcard $(SMB_DIR)/lib/*.c)
build/smb2/.done: $(SMB_SRCS) $(SMB_DIR)/config.h
	mkdir -p build/smb2 && cd build/smb2 && $(CC) -target x86_64-sie-ps5 -O2 -w -DHAVE_CONFIG_H -I../../$(SMB_DIR) \
		-I../../$(SMB_DIR)/include -I../../$(SMB_DIR)/include/smb2 -I../../$(SMB_DIR)/lib -c $(addprefix ../../,$(SMB_SRCS)) && touch .done

PLAYER_SRCS := src/vip/player.c src/vip/game_hook.c src/vip/pad.c src/vip/wheel_icon.c src/vip/picture.c \
               src/vip/foot_audio.c src/vip/directory.c src/player/audio_stream.c src/player/as_core.c \
               src/player/resampler.c src/player/fx.c src/player/soundcloud.c src/player/hls_aac.c src/player/fmp4.c src/player/web.c \
               src/player/netfs.c src/player/jellyfin.c src/player/dlna.c src/player/klock.c
PLAYER_DEPS := $(wildcard src/player/*.h src/vip/*.h) $(PAGE_H)

$(PLAYER): build/smb2/.done $(PLAYER_SRCS) $(PLAYER_DEPS)
	$(CC) $(CFLAGS) -Isrc/player -Isrc/third_party -Ibuild $(SMB_INC) -o $@ $(PLAYER_SRCS) build/smb2/*.o \
		$(FAAD_FLAGS) $(FAAD_SRCS) $(NET_LIBS) -lkernel_sys -lSceSystemService -lpthread -lkernel

$(FONT_H): assets/Roboto-Medium.ttf tools/embed.py
	$(PYTHON) tools/embed.py $< $@ g_roboto_ttf
# the web page, built into the player (web.c serves it)
$(PAGE_H): web/index.html tools/embed.py
	$(PYTHON) tools/embed.py $< $@ g_index_html

MENU_DEPS := src/menu/add_text.h src/menu/add_view.h src/menu/add_net.h src/menu/logos.h src/menu/qr3.h src/menu/rm_block.h src/menu/rm_cave.h src/vip/genres.h src/player/radio_version.h \
             src/player/sysinfo.h src/player/mvfg_bridge.h src/player/lang.h src/player/logs.h src/player/klock.h $(FONT_H)

$(MENU): src/menu/menu.c src/player/klock.c $(MENU_DEPS)
	$(CC) $(CFLAGS) -Isrc/third_party -Ibuild -o $@ src/menu/menu.c src/player/klock.c -lkernel_sys -lSceSystemService -lpthread -lkernel

# The release: player and menu as two threads of one process (src/one/main.c). The same sources once more, player.c
# and menu.c each as its own translation unit with its main renamed; every other source, klock.c with the one lock
# among them, is linked once.
$(ONE): build/smb2/.done $(PLAYER_SRCS) $(PLAYER_DEPS) src/menu/menu.c $(MENU_DEPS) src/one/main.c
	mkdir -p build/one
	$(CC) $(CFLAGS) -DRADIO_ONE -Dmain=player_main -Isrc/player -Isrc/third_party -Ibuild $(SMB_INC) -I$(SDK)/target/include \
		-c src/vip/player.c -o build/one/player.o
	$(CC) $(CFLAGS) -DRADIO_ONE -Dmain=menu_main -Isrc/third_party -Ibuild -c src/menu/menu.c -o build/one/menu.o
	$(CC) $(CFLAGS) -DRADIO_ONE -Isrc/player -Isrc/third_party -Ibuild $(SMB_INC) -o $@ src/one/main.c build/one/player.o \
		build/one/menu.o $(filter-out src/vip/player.c,$(PLAYER_SRCS)) build/smb2/*.o \
		$(FAAD_FLAGS) $(FAAD_SRCS) $(NET_LIBS) -lkernel_sys -lSceSystemService -lpthread -lkernel

preview: build/menu-preview
build/menu-preview: src/menu/menu.c $(MENU_DEPS)
	$(HOSTCC) -DHOST -O1 -Isrc/third_party -Isrc/player -Ibuild -o $@ src/menu/menu.c -lm

# ---- host tests ----

T := build/test

build/host-smb2/.done: $(SMB_SRCS) $(SMB_DIR)/config.h
	mkdir -p build/host-smb2 && cd build/host-smb2 && $(HOSTCC) -O1 -w -DHAVE_CONFIG_H -I../../$(SMB_DIR) \
		-I../../$(SMB_DIR)/include -I../../$(SMB_DIR)/include/smb2 -I../../$(SMB_DIR)/lib -c $(addprefix ../../,$(SMB_SRCS)) && touch .done

TESTS := audio_stream resampler fx jsmin m3u music shuffle qr3 directory label lang picture web netfs soundcloud fmp4 radio_hook logs sysinfo instance

$(T)/audio_stream: tests/audio_stream_test.c src/player/as_core.c src/player/as_core.h
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/player -o $@ tests/audio_stream_test.c src/player/as_core.c -lpthread
$(T)/resampler: tests/resampler_test.c src/player/resampler.c src/player/resampler.h
	$(HOSTCC) $(HOSTCFLAGS) -O2 -Isrc/player -o $@ tests/resampler_test.c src/player/resampler.c -lm
$(T)/fx: tests/fx_test.c src/player/fx.c src/player/fx.h
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/player -o $@ tests/fx_test.c src/player/fx.c -lm
$(T)/jsmin $(T)/m3u $(T)/music $(T)/shuffle $(T)/logs $(T)/sysinfo $(T)/instance: $(T)/%: tests/%_test.c $(wildcard src/player/*.h)
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/player -o $@ $<
$(T)/soundcloud: tests/soundcloud_test.c src/player/soundcloud.c src/player/soundcloud.h
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/player -o $@ tests/soundcloud_test.c -lpthread
$(T)/fmp4: tests/fmp4_test.c src/player/fmp4.c src/player/fmp4.h
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/player -o $@ tests/fmp4_test.c src/player/fmp4.c
$(T)/radio_hook: tests/radio_hook_test.c src/vip/cave/radio_hook.c
	$(HOSTCC) $(HOSTCFLAGS) -o $@ tests/radio_hook_test.c
$(T)/qr3: tests/qr3_test.c src/menu/qr3.h
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/menu -o $@ $<
$(T)/directory: tests/directory_test.c src/vip/directory.c src/vip/directory.h
	$(HOSTCC) $(HOSTCFLAGS) -DDIR_NO_NET -Isrc/vip -o $@ tests/directory_test.c src/vip/directory.c
$(T)/label: tests/label_test.c src/vip/label.h src/player/lang.h
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/vip -o $@ $<
$(T)/lang: tests/lang_test.c src/player/lang.h $(FONT_H)
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/player -Isrc/third_party -Ibuild -o $@ $< -lm
$(T)/picture: tests/picture_test.c src/vip/picture.c src/vip/picture.h
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/vip -o $@ tests/picture_test.c src/vip/picture.c
$(T)/web: tests/web_test.c tests/sc_stub.c src/player/web.c src/player/web.h $(PAGE_H)
	$(HOSTCC) $(HOSTCFLAGS) -DSEND_SECONDS=1 -DWEB_IP_SECONDS=1 -DWEB_TEST_SNDBUF=4096 -Isrc/player -Ibuild -o $@ tests/web_test.c src/player/web.c tests/sc_stub.c -lpthread
$(T)/netfs: build/host-smb2/.done tests/netfs_test.c src/player/netfs.c src/player/jellyfin.c src/player/dlna.c
	$(HOSTCC) $(HOSTCFLAGS) -Isrc/player $(SMB_INC) -o $@ tests/netfs_test.c src/player/netfs.c src/player/jellyfin.c \
		src/player/dlna.c build/host-smb2/*.o -lpthread

$(addprefix $(T)/,$(TESTS)): | $(T)
$(T):
	mkdir -p $@

test: $(addprefix $(T)/,$(TESTS)) build/menu-preview
	@set -e; for t in audio_stream resampler fx jsmin m3u music shuffle directory label lang picture netfs soundcloud fmp4 radio_hook sysinfo instance; do \
		echo "== $$t"; ./$(T)/$$t > $(T)/$$t.log 2>&1 || { cat $(T)/$$t.log; exit 1; }; tail -n 1 $(T)/$$t.log; done
	@echo "== web"; d=$$(mktemp -d); ./$(T)/web $$d > $(T)/web.log 2>&1 || { cat $(T)/web.log; exit 1; }; rm -rf $$d; tail -n 1 $(T)/web.log
	@echo "== logs"; d=$$(mktemp -d); ./$(T)/logs $$d > $(T)/logs.log 2>&1 || { cat $(T)/logs.log; exit 1; }; rm -rf $$d; tail -n 1 $(T)/logs.log
	@echo "== qr3"; if $(PYTHON) -c "import qrcode" 2>/dev/null; then $(PYTHON) tests/qr3_check.py $(T)/qr3; \
		else ./$(T)/qr3 http://192.0.2.1:9180 > /dev/null && echo "built and ran; the comparison needs the qrcode package"; fi
	@set -e; for c in icon_cave out_cave rm_cave; do echo "== $$c"; \
		$(PYTHON) tests/$${c}_check.py > $(T)/$$c.log 2>&1 || { cat $(T)/$$c.log; exit 1; }; tail -n 1 $(T)/$$c.log; done
	@echo "== i18n"; if command -v node > /dev/null 2>&1; then node tests/i18n_check.js; else echo "skipped: node missing"; fi
	@echo "== menu preview"; d=$$(mktemp -d); ./build/menu-preview $$d $(T)/menu.ppm; rm -rf $$d
	@echo "== kernel lock"; $(PYTHON) tools/check_klock.py

clean:
	rm -rf build $(PLAYER) $(MENU) $(ONE)

# Trimhack: NetHack 3.6.7 for the TrimUI Brick / Brick Pro under MustardOS (muOS).
#
#   make              desktop build (needs SDL2 dev files): build/desktop/trimhack
#   make run          run the desktop build in a window (keyboard or gamepad)
#   make device       cross-compile with zig for the device: build/device/trimhack
#   make package      build/Trimhack-mustardos.muxapp (copy to ARCHIVE/, install in Archive Manager)
#   make install SD=/path/to/card
#
# NetHack's source is fetched (pinned tag) into build/nethack and patched with
# patches/nethack-3.6.7-trimui.patch. Its data files (nhdat) are built once on
# this machine: they are the same for the device (both are LP64 little-endian).
#
# zig: ZIG=/path/to/zig, or `pip install ziglang==0.14.1` (used as `python3 -m ziglang`)

NAME     := Trimhack
APP      := trimhack
# the version: src/version.h, or VERSION=x.y.z (a release is built as its tag's version)
VERSION  ?= $(shell sed -n 's/^\#define TRIMHACK_VERSION "\([^"]*\)".*/\1/p' src/version.h)
NHTAG    := NetHack-3.6.7_Released
NHURL    := https://github.com/NetHack/NetHack.git
NH       := build/nethack
ZIG      ?= $(shell command -v zig 2>/dev/null || echo python3 -m ziglang)
ZTARGET  := aarch64-linux-gnu.2.28
CPU      := cortex_a53
SDL_INC  := third_party/SDL2-2.30.9-headers

# must match port/hints-host (the data files and date.h are built with these)
NHDEFS   := -DNOTPARMDECL -DDLB -DTRIMUI_GRAPHICS -DNOTTYGRAPHICS \
            -DDEFAULT_WINDOW_SYS=\"trimui\" -DHACKDIR=\".\" -DTIMED_DELAY -DDUMPLOG \
            -DTRIMHACK_VERSION=\"$(VERSION)\"

HACKCSRC := allmain.c alloc.c apply.c artifact.c attrib.c ball.c bones.c \
	botl.c cmd.c dbridge.c decl.c detect.c dig.c display.c dlb.c do.c \
	do_name.c do_wear.c dog.c dogmove.c dokick.c dothrow.c drawing.c \
	dungeon.c eat.c end.c engrave.c exper.c explode.c extralev.c \
	files.c fountain.c hack.c hacklib.c invent.c isaac64.c light.c \
	lock.c mail.c makemon.c mapglyph.c mcastu.c mhitm.c mhitu.c \
	minion.c mklev.c mkmap.c mkmaze.c mkobj.c mkroom.c mon.c mondata.c \
	monmove.c monst.c mplayer.c mthrowu.c muse.c music.c o_init.c \
	objects.c objnam.c options.c pager.c pickup.c pline.c polyself.c \
	potion.c pray.c priest.c quest.c questpgr.c read.c rect.c region.c \
	restore.c rip.c rnd.c role.c rumors.c save.c shk.c shknam.c sit.c \
	sounds.c sp_lev.c spell.c steal.c steed.c sys.c teleport.c timeout.c \
	topten.c track.c trap.c u_init.c uhitm.c vault.c version.c vision.c \
	weapon.c were.c wield.c windows.c wizard.c worm.c worn.c write.c zap.c \
	vis_tab.c tile.c
SYSCSRC  := sys/share/ioctl.c sys/unix/unixmain.c \
	sys/unix/unixunix.c sys/unix/unixres.c sys/share/posixregex.c
PORTSRC  := $(wildcard src/*.c) third_party/brick/brick_input.c
GAMESRC  := $(addprefix $(NH)/src/,$(HACKCSRC)) $(addprefix $(NH)/,$(SYSCSRC)) $(PORTSRC)

INCS     := -I$(NH)/include -Isrc -Ithird_party/brick -Ithird_party/stb
CWARN    := -w
CFLAGS   ?= -O2
GCFLAGS  := $(CFLAGS) -std=gnu11 $(CWARN) $(INCS) $(NHDEFS)

DESK_OBJ := $(addprefix build/obj-desktop/,$(notdir $(GAMESRC:.c=.o)))
DEV_OBJ  := $(addprefix build/obj-device/,$(notdir $(GAMESRC:.c=.o)))
vpath %.c $(NH)/src $(NH)/sys/share $(NH)/sys/unix src third_party/brick

SDL_DESK := $(shell sdl2-config --cflags 2>/dev/null | sed 's|-I\([^ ]*\)/SDL2|-I\1|')
DEV_CC    = $(ZIG) cc -target $(ZTARGET) -mcpu=$(CPU)

# files in nhdat (the dlb archive) and next to it
DATDLB   := help hh cmdhelp keyhelp history opthelp wizhelp dungeon tribute \
	asmodeus.lev baalz.lev bigrm-*.lev castle.lev fakewiz?.lev \
	juiblex.lev knox.lev medusa-?.lev minend-?.lev minefill.lev \
	minetn-?.lev oracle.lev orcus.lev sanctum.lev soko?-?.lev \
	tower?.lev valley.lev wizard?.lev \
	astral.lev air.lev earth.lev fire.lev water.lev \
	???-goal.lev ???-fil?.lev ???-loca.lev ???-strt.lev \
	bogusmon data engrave epitaph oracles options quest.dat rumors
DATNODLB := license symbols

all: desktop

# the objects depend on the version they were built as
build/version.stamp: FORCE
	@mkdir -p build
	@echo '$(VERSION)' | cmp -s - $@ || echo '$(VERSION)' > $@
FORCE:
build/obj-desktop/wintrimui.o build/obj-device/wintrimui.o: build/version.stamp

# ---------------------------------------------------------------- NetHack source
$(NH)/.patched: patches/nethack-3.6.7-trimui.patch
	rm -rf $(NH)
	mkdir -p build
	git clone -q --depth 1 --branch $(NHTAG) $(NHURL) $(NH)
	patch -d $(NH) -p1 < patches/nethack-3.6.7-trimui.patch
	touch $@

# ---------------------------------------------------------------- host tools and data
$(NH)/.hostdata: $(NH)/.patched port/hints-host
	cp port/hints-host $(NH)/sys/unix/hints/trimui-host
	cd $(NH) && sh sys/unix/setup.sh sys/unix/hints/trimui-host
	cp $(NH)/sys/share/lev_yacc.c $(NH)/sys/share/lev_lex.c \
	   $(NH)/sys/share/dgn_yacc.c $(NH)/sys/share/dgn_lex.c $(NH)/util/
	cp $(NH)/sys/share/lev_comp.h $(NH)/sys/share/dgn_comp.h $(NH)/include/
	touch $(NH)/util/lev_yacc.c $(NH)/util/lev_lex.c $(NH)/util/dgn_yacc.c \
	   $(NH)/util/dgn_lex.c $(NH)/include/lev_comp.h $(NH)/include/dgn_comp.h
	MAKEFLAGS= $(MAKE) -j1 -C $(NH)/util makedefs lev_comp dgn_comp dlb
	MAKEFLAGS= $(MAKE) -j1 -C $(NH)/util ../include/onames.h ../include/pm.h ../include/vis_tab.h ../src/vis_tab.c
	cd $(NH)/util && ./makedefs -v
	MAKEFLAGS= $(MAKE) -j1 -C $(NH)/dat data rumors oracles options quest.dat engrave epitaph \
	   bogusmon dungeon spec_levs quest_levs
	cd $(NH)/dat && LC_ALL=C ../util/dlb cf nhdat $(DATDLB)
	MAKEFLAGS= $(MAKE) -j1 -C $(NH)/util tile2bmp tilemap ../src/tile.c
	MAKEFLAGS= $(MAKE) -j1 -C $(NH)/dat nhtiles.bmp
	touch $@

hostdata: $(NH)/.hostdata

# the game's sources are only known once NetHack is fetched
$(GAMESRC): | $(NH)/.hostdata

# ---------------------------------------------------------------- desktop build
desktop: build/desktop/$(APP)

build/obj-desktop/%.o: %.c $(NH)/.hostdata $(wildcard src/*.h) | build/obj-desktop
	$(CC) $(GCFLAGS) $(SDL_DESK) -c -o $@ $<

build/desktop/$(APP): $(DESK_OBJ) | build/desktop
	$(CC) -o $@ $(DESK_OBJ) $(shell sdl2-config --libs) -lm

# renders every ambience and effect through SDL's disk driver (no device needed)
audiotest: build/audiotest gamedir-desktop
	cd build/desktop && SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=../audiotest.raw ../audiotest

build/audiotest: tools/audiotest.c src/tui_audio.c src/tui_cfg.c src/tui.h
	$(CC) -O2 -std=gnu11 -Wall $(SDL_DESK) -Isrc -Ithird_party/brick -o $@ tools/audiotest.c \
		src/tui_audio.c src/tui_cfg.c $(shell sdl2-config --libs) -lm

run: desktop gamedir-desktop
	cd build/desktop && TRIMHACK_WINDOWED=1 NETHACKDIR=$$PWD ./$(APP)

gamedir-desktop: $(NH)/.hostdata
	$(MAKE) gamedir DEST=build/desktop

# ---------------------------------------------------------------- device build (zig)
device: build/device/$(APP)

build/obj-device/%.o: %.c $(NH)/.hostdata $(wildcard src/*.h) | build/obj-device
	$(DEV_CC) $(GCFLAGS) -I$(SDL_INC) -c -o $@ $<

# a stand-in libSDL2-2.0.so.0: the device's own SDL2 is loaded at run time
build/sdl2/libSDL2-2.0.so.0: tools/mksdlstub.py $(PORTSRC)
	@mkdir -p build/sdl2
	python3 tools/mksdlstub.py build/sdl2/sdl2_stub.c $(PORTSRC)
	$(ZIG) cc -target $(ZTARGET) -shared -Wl,-soname,libSDL2-2.0.so.0 -o $@ build/sdl2/sdl2_stub.c

build/device/$(APP): $(DEV_OBJ) build/sdl2/libSDL2-2.0.so.0 | build/device
	$(DEV_CC) -o $@ $(DEV_OBJ) build/sdl2/libSDL2-2.0.so.0 -lm -Wl,--allow-shlib-undefined -s

build/obj-desktop build/obj-device build/desktop build/device:
	mkdir -p $@

# ---------------------------------------------------------------- game folder
# the sound effects, made by tools/gensounds.py
SOUNDS   := hit miss kill hurt door_open door_close door_locked kick stairs levelup eat drink \
	pray death pickup coins
build/sounds/.made: tools/gensounds.py
	python3 tools/gensounds.py build/sounds
	touch $@

# Fendeep, Trimhack's painted tileset (tools/tileset/fendeep.py; needs Pillow)
build/dumpdata: tools/tileset/dumpdata.c $(NH)/.hostdata
	$(CC) -O -std=gnu11 -w -I$(NH)/include -DNOTPARMDECL -DDLB -DTRIMUI_GRAPHICS -DNOTTYGRAPHICS \
		-o $@ $< $(NH)/src/monst.o $(NH)/src/objects.o

build/tiledata.txt: build/dumpdata
	build/dumpdata > $@

build/fendeep.bmp: build/tiledata.txt $(wildcard tools/tileset/*.py)
	cd tools/tileset && python3 fendeep.py ../../$(NH) ../../build/tiledata.txt ../../$@ ../../build/fendeep-sheet.png

fendeep: build/fendeep.bmp

# DEST gets the game's read-only files (data, config, font, tiles, sounds)
gamefiles: build/sounds/.made build/fendeep.bmp
	@test -n "$(DEST)" || (echo "usage: make gamefiles DEST=dir" && exit 1)
	mkdir -p $(DEST)/sounds
	cp $(addprefix build/sounds/,$(addsuffix .wav,$(SOUNDS))) package/sounds.txt $(DEST)/sounds/
	cp build/fendeep.bmp $(DEST)/
	cp $(NH)/dat/nhdat $(NH)/dat/nhtiles.bmp $(addprefix $(NH)/dat/,$(DATNODLB)) $(DEST)/
	cp package/sysconf package/DejaVuSansMono.ttf package/DejaVu-LICENSE.txt $(DEST)/
	cp package/nethackrc $(DEST)/nethackrc.default

# a playable folder for the desktop build: the files above, plus what the
# game writes (on the device launch.sh makes these)
gamedir: gamefiles
	mkdir -p $(DEST)/save $(DEST)/dumplog
	test -f $(DEST)/.nethackrc || cp package/nethackrc $(DEST)/.nethackrc
	touch $(DEST)/perm $(DEST)/record $(DEST)/logfile $(DEST)/xlogfile

# ---------------------------------------------------------------- MustardOS package
package: build/device/$(APP) $(NH)/.hostdata
	rm -rf build/mux build/$(NAME)-mustardos.muxapp
	mkdir -p build/mux/$(NAME)/glyph
	$(MAKE) gamefiles DEST=build/mux/$(NAME)
	cp build/device/$(APP) package/launch.sh package/mux_launch.sh package/wake_screen.sh \
	   package/README.txt build/mux/$(NAME)/
	cp $(NH)/dat/license build/mux/$(NAME)/NetHack-LICENSE.txt
	cp package/glyph/$(APP).svg build/mux/$(NAME)/glyph/
	chmod +x build/mux/$(NAME)/launch.sh build/mux/$(NAME)/mux_launch.sh \
	   build/mux/$(NAME)/wake_screen.sh build/mux/$(NAME)/$(APP)
	echo $(VERSION) > build/mux/$(NAME)/VERSION
	cd build/mux && zip -qr ../$(NAME)-mustardos.muxapp $(NAME)
	@if unzip -Z1 build/$(NAME)-mustardos.muxapp | grep -E '^/|(^|/)\.\.(/|$$)'; then \
	   echo "bad paths in the archive" && exit 1; fi
	@echo "build/$(NAME)-mustardos.muxapp: copy it into ARCHIVE/ and install it from the Archive Manager"

install: package
	@test -n "$(SD)" || (echo "usage: make install SD=/path/to/card" && exit 1)
	mkdir -p "$(SD)/MUOS/application/$(NAME)"
	cp -r build/mux/$(NAME)/. "$(SD)/MUOS/application/$(NAME)/"
	sync

version:
	@echo $(VERSION)

clean:
	rm -rf build/obj-desktop build/obj-device build/desktop build/device build/sdl2 build/mux build/*.muxapp

distclean:
	rm -rf build

.PHONY: version all desktop device run audiotest fendeep gamefiles gamedir gamedir-desktop package install clean distclean hostdata

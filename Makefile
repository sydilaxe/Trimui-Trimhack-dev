# Trimhack: NetHack 5.0 for the TrimUI Brick / Brick Pro under MustardOS (muOS).
#
#   make              desktop build (needs SDL2 dev files): build/desktop/trimhack
#   make run          run the desktop build in a window (keyboard or gamepad)
#   make device       cross-compile with zig for the device: build/device/trimhack
#   make package      build/Trimhack-mustardos.muxapp (copy to ARCHIVE/, install in Archive Manager)
#   make install SD=/path/to/card
#   make manual       build/Trimhack-Manual.pdf from docs/manual.md
#
# NetHack's source is fetched (pinned tag, its own Lua included) into
# build/nethack5 and patched with patches/nethack-5.0.1-trimui.patch. Its data
# files (nhdat) are built once on this machine: they are the same for the
# device (both are LP64 little-endian).
#
# zig: ZIG=/path/to/zig, or `pip install ziglang==0.14.1` (used as `python3 -m ziglang`)
#
# NHV=3 builds the older NetHack 3.6.7 port instead (build/nethack, and
# build/desktop-nh3, build/device-nh3 for the game), so both can sit side by
# side: make NHV=3 run, make NHV=3 package. Objects and generated data are
# kept apart by version (build/obj-desktop-nh5, build/fendeep-nh5.bmp, ...).

NAME     := Trimhack
APP      := trimhack
# the version: src/version.h, or VERSION=x.y.z (a release is built as its tag's version)
VERSION  ?= $(shell sed -n 's/^\#define TRIMHACK_VERSION "\([^"]*\)".*/\1/p' src/version.h)
NHV      ?= 5
NHURL    := https://github.com/NetHack/NetHack.git
ifeq ($(NHV),5)
V        :=
NHTAG    := NetHack-5.0.1_Release
NHPATCH  := patches/nethack-5.0.1-trimui.patch
NH       := build/nethack5
else
V        := -nh3
NHTAG    := NetHack-3.6.7_Released
NHPATCH  := patches/nethack-3.6.7-trimui.patch
NH       := build/nethack
endif
# the Fendeep tiles for this NetHack's tile list
FENDEEP_BMP := build/fendeep-nh$(NHV).bmp
# Lamplit and the 3D view, from Super-duper NetHack's models: NetHack 5.0 only
ifeq ($(NHV),5)
LAMPLIT  := build/lamplit-nh5.bmp build/lamplit-nh5.3d build/fendeep.3dt
endif
ZIG      ?= $(shell command -v zig 2>/dev/null || echo python3 -m ziglang)
ZTARGET  := aarch64-linux-gnu.2.28
CPU      := cortex_a53
SDL_INC  := third_party/SDL2-2.30.9-headers

ifeq ($(NHV),5)
NHDEFS   := -DDLB -DTRIMUI_GRAPHICS -DNOTTYGRAPHICS -DTILES_IN_GLYPHMAP \
            -DDEFAULT_WINDOW_SYS=\"trimui\" -DHACKDIR=\".\" -DTIMED_DELAY -DDUMPLOG \
            -DTRIMHACK_VERSION=\"$(VERSION)\" -DTRIMHACK_NH5 -DSND_LIB_TRIMUI
HACKCSRC := allmain.c alloc.c apply.c artifact.c attrib.c ball.c bones.c botl.c calendar.c \
	cfgfiles.c cmd.c coloratt.c dbridge.c decl.c detect.c dig.c display.c dlb.c do.c \
	do_name.c do_wear.c dog.c dogmove.c dokick.c dothrow.c drawing.c dungeon.c earlyarg.c \
	eat.c end.c engrave.c exper.c explode.c extralev.c files.c fountain.c getpos.c glyphs.c \
	hack.c hackperm.c hacklib.c iactions.c insight.c invent.c isaac64.c light.c lock.c mail.c makemon.c \
	mcastu.c mdlib.c mhitm.c mhitu.c minion.c mklev.c mkmap.c mkmaze.c mkobj.c mkroom.c mon.c \
	mondata.c monmove.c monst.c mplayer.c mthrowu.c muse.c music.c nhlua.c nhlsel.c nhlobj.c \
	nhmd4.c objects.c o_init.c objnam.c options.c pager.c pickup.c pline.c polyself.c \
	potion.c pray.c priest.c quest.c questpgr.c read.c rect.c region.c report.c restore.c \
	revision.c rip.c rnd.c role.c rumors.c save.c selvar.c sfbase.c sfstruct.c shk.c shknam.c sit.c \
	sounds.c sp_lev.c spell.c stairs.c symbols.c sys.c steal.c steed.c strutil.c teleport.c \
	timeout.c topten.c track.c trap.c u_init.c uhitm.c utf8map.c vault.c vision.c weapon.c \
	were.c wield.c windows.c wizard.c wizcmds.c worm.c worn.c write.c zap.c version.c date.c \
	tile.c
SYSCSRC  := sys/share/ioctl.c sys/unix/unixmain.c \
	sys/unix/unixunix.c sys/unix/unixres.c sys/share/posixregex.c
# Lua, compiled into the game (NetHack's own copy: nhlua/lua)
LUACSRC  := lapi.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c llex.c lmem.c \
	lobject.c lopcodes.c lparser.c lstate.c lstring.c ltable.c ltm.c lundump.c lvm.c \
	lzio.c lauxlib.c lbaselib.c ldblib.c liolib.c lmathlib.c loslib.c ltablib.c \
	lstrlib.c lutf8lib.c loadlib.c lcorolib.c linit.c
LUADEFS  := -DLUA_USE_POSIX
LUADIR   := $(NH)/nhlua/lua/src
else
# must match port/hints-host (3.6.7) (the data files and date.h are built with these)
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
LUACSRC  :=
endif
PORTSRC  := $(wildcard src/*.c) third_party/brick/brick_input.c
GAMESRC  := $(addprefix $(NH)/src/,$(HACKCSRC)) $(addprefix $(NH)/,$(SYSCSRC)) $(PORTSRC)
LUASRC   := $(addprefix $(LUADIR)/,$(LUACSRC))

INCS     := -I$(NH)/include -Isrc -Ithird_party/brick -Ithird_party/stb -Ithird_party/mbedtls/include \
            $(addprefix -I,$(LUADIR))
CWARN    := -w
CFLAGS   ?= -O2
GCFLAGS  := $(CFLAGS) -std=gnu11 $(CWARN) $(INCS) $(NHDEFS)

DESK_OBJ := $(addprefix build/obj-desktop-nh$(NHV)/,$(notdir $(GAMESRC:.c=.o)))
DEV_OBJ  := $(addprefix build/obj-device-nh$(NHV)/,$(notdir $(GAMESRC:.c=.o)))
DESK_LUA := $(addprefix build/lua-desktop/,$(LUACSRC:.c=.o))
DEV_LUA  := $(addprefix build/lua-device/,$(LUACSRC:.c=.o))
# Lua's sources arrive with the NetHack clone
$(LUASRC): $(NH)/.patched ;
vpath %.c $(NH)/src $(NH)/sys/share $(NH)/sys/unix src third_party/brick

SDL_DESK := $(shell sdl2-config --cflags 2>/dev/null | sed 's|-I\([^ ]*\)/SDL2|-I\1|')
DEV_CC    = $(ZIG) cc -target $(ZTARGET) -mcpu=$(CPU)

# files in nhdat (the dlb archive) and next to it
ifeq ($(NHV),5)
DATDLB   := help hh cmdhelp keyhelp history opthelp optmenu usagehlp wizhelp dungeon.lua \
	tribute asmodeus.lua baalz.lua bigrm-*.lua castle.lua fakewiz?.lua juiblex.lua knox.lua \
	medusa-?.lua minend-?.lua minefill.lua minetn-?.lua oracle.lua orcus.lua sanctum.lua \
	soko?-?.lua tower?.lua valley.lua wizard?.lua nhcore.lua nhlib.lua themerms.lua \
	astral.lua air.lua earth.lua fire.lua water.lua hellfill.lua tut-?.lua \
	???-goal.lua ???-fil?.lua ???-loca.lua ???-strt.lua \
	bogusmon data engrave epitaph oracles options quest.lua rumors
else
DATDLB   := help hh cmdhelp keyhelp history opthelp wizhelp dungeon tribute \
	asmodeus.lev baalz.lev bigrm-*.lev castle.lev fakewiz?.lev \
	juiblex.lev knox.lev medusa-?.lev minend-?.lev minefill.lev \
	minetn-?.lev oracle.lev orcus.lev sanctum.lev soko?-?.lev \
	tower?.lev valley.lev wizard?.lev \
	astral.lev air.lev earth.lev fire.lev water.lev \
	???-goal.lev ???-fil?.lev ???-loca.lev ???-strt.lev \
	bogusmon data engrave epitaph oracles options quest.dat rumors
endif
DATNODLB := license symbols

all: desktop

# --- Mbed TLS (Apache-2.0) for the self-updater's HTTPS, from a pinned release, not committed;
# each toolchain builds its own libmbedtls.a with tools/mbedtls.mk (as in the other sydilaxe apps)
MBED_VER := 3.6.7
MBED_SHA := a7e8bcbec0e6f761b4af24f25677626b35f762f68eef79c08677a363212d11f6
MBED_DIR := third_party/mbedtls
MBED_URL := https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$(MBED_VER)/mbedtls-$(MBED_VER).tar.bz2
MBED_SRC := $(MBED_DIR)/.v$(MBED_VER)
$(MBED_SRC):
	rm -rf $(MBED_DIR) && mkdir -p $(MBED_DIR)
	curl -sSL -o $(MBED_DIR).tar.bz2 $(MBED_URL) || wget -qO $(MBED_DIR).tar.bz2 $(MBED_URL)
	echo "$(MBED_SHA)  $(MBED_DIR).tar.bz2" | sha256sum -c --quiet || (rm -f $(MBED_DIR).tar.bz2; false)
	tar -xjf $(MBED_DIR).tar.bz2 -C $(MBED_DIR) --strip-components=1
	rm $(MBED_DIR).tar.bz2
	touch $@

build/zig/libmbedtls.a: $(MBED_SRC)
	MAKEFLAGS= $(MAKE) -f tools/mbedtls.mk OUT=build/zig MBED_DIR=$(MBED_DIR) \
		CC="$(ZIG) cc -target $(ZTARGET) -mcpu=$(CPU)" AR="$(ZIG) ar" MBED_CFLAGS=-O2

build/host/libmbedtls.a: $(MBED_SRC)
	MAKEFLAGS= $(MAKE) -f tools/mbedtls.mk OUT=build/host MBED_DIR=$(MBED_DIR) CC="$(CC)" AR=ar MBED_CFLAGS=-O2

# the host updater: what the game does on "Update", from the command line (tools/update_tool.c)
build/trimhack_update: tools/update_tool.c src/update.c src/net.c src/update.h src/net.h build/host/libmbedtls.a
	$(CC) -O2 -std=gnu11 -Isrc -I$(MBED_DIR)/include -o $@ tools/update_tool.c src/update.c src/net.c \
		build/host/libmbedtls.a -lpthread

# installs a fake release over a test app folder, the way the game updates itself
update-test: build/trimhack_update
	sh tools/update_test.sh

# the update from inside the game: the slot screen's offer, and START > Check for updates
update-game-test: desktop $(FENDEEP_BMP)
	sh tools/update_game_test.sh

# the objects depend on the version they were built as
build/version.stamp: FORCE
	@mkdir -p build
	@echo '$(VERSION)' | cmp -s - $@ || echo '$(VERSION)' > $@
FORCE:
build/obj-desktop-nh$(NHV)/wintrimui.o build/obj-device-nh$(NHV)/wintrimui.o: build/version.stamp

# ---------------------------------------------------------------- NetHack source
$(NH)/.patched: $(NHPATCH)
	rm -rf $(NH)
	mkdir -p build
	git clone -q --depth 1 --branch $(NHTAG) $(NHURL) $(NH)
	patch -d $(NH) -p1 < $(NHPATCH)
	touch $@

# ---------------------------------------------------------------- host tools and data
ifeq ($(NHV),5)
# NetHack 5.0's own Linux hints build the host tools (makedefs, dlb, tilemap,
# tile2bmp); the data they make is the same on the device.
$(NH)/.hostdata: $(NH)/.patched
	cd $(NH) && sh sys/unix/setup.sh sys/unix/hints/linux.501
	MAKEFLAGS= $(MAKE) -j1 -C $(NH)/util makedefs dlb tilemap tile2bmp ../src/tile.c
	cd $(NH)/util && ./makedefs -v
	MAKEFLAGS= $(MAKE) -j1 -C $(NH)/dat spec_levs quest_levs bogusmon data engrave \
	   epitaph oracles options rumors nhtiles.bmp
	cd $(NH)/dat && LC_ALL=C ../util/dlb cf nhdat $(DATDLB)
	touch $@
else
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
endif

hostdata: $(NH)/.hostdata

# the game's sources are only known once NetHack is fetched
$(GAMESRC): | $(NH)/.hostdata

# ---------------------------------------------------------------- desktop build
desktop: build/desktop$(V)/$(APP)

build/obj-desktop-nh$(NHV)/%.o: %.c $(NH)/.hostdata $(wildcard src/*.h) $(MBED_SRC) | build/obj-desktop-nh$(NHV)
	$(CC) $(GCFLAGS) $(SDL_DESK) -c -o $@ $<

$(DESK_LUA): build/lua-desktop/%.o: $(LUADIR)/%.c | build/lua-desktop
	$(CC) -O2 -std=gnu99 -w $(LUADEFS) -c -o $@ $<

build/desktop$(V)/$(APP): $(DESK_OBJ) $(DESK_LUA) build/host/libmbedtls.a | build/desktop$(V)
	$(CC) -o $@ $(DESK_OBJ) $(DESK_LUA) build/host/libmbedtls.a $(shell sdl2-config --libs) -lm -lpthread

# renders every ambience and effect through SDL's disk driver (no device needed)
audiotest: build/audiotest gamedir-desktop
	cd build/desktop && SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=../audiotest.raw ../audiotest

build/audiotest: tools/audiotest.c src/tui_audio.c src/tui_cfg.c src/tui.h
	$(CC) -O2 -std=gnu11 -w $(SDL_DESK) -Isrc -Ithird_party/brick -Ithird_party/stb -o $@ tools/audiotest.c \
		src/tui_audio.c src/tui_cfg.c $(shell sdl2-config --libs) -lm

run: desktop gamedir-desktop
	cd build/desktop$(V) && TRIMHACK_WINDOWED=1 NETHACKDIR=$$PWD ./$(APP)

gamedir-desktop: $(NH)/.hostdata
	$(MAKE) gamedir DEST=build/desktop$(V)

# ---------------------------------------------------------------- device build (zig)
device: build/device$(V)/$(APP)

build/obj-device-nh$(NHV)/%.o: %.c $(NH)/.hostdata $(wildcard src/*.h) $(MBED_SRC) | build/obj-device-nh$(NHV)
	$(DEV_CC) $(GCFLAGS) -DTRIMHACK_DEVICE -I$(SDL_INC) -c -o $@ $<

$(DEV_LUA): build/lua-device/%.o: $(LUADIR)/%.c | build/lua-device
	$(DEV_CC) -O2 -std=gnu99 -w $(LUADEFS) -c -o $@ $<

# a stand-in libSDL2-2.0.so.0: the device's own SDL2 is loaded at run time
build/sdl2/libSDL2-2.0.so.0: tools/mksdlstub.py $(PORTSRC)
	@mkdir -p build/sdl2
	python3 tools/mksdlstub.py build/sdl2/sdl2_stub.c $(PORTSRC)
	$(ZIG) cc -target $(ZTARGET) -shared -Wl,-soname,libSDL2-2.0.so.0 -o $@ build/sdl2/sdl2_stub.c

build/device$(V)/$(APP): $(DEV_OBJ) $(DEV_LUA) build/zig/libmbedtls.a build/sdl2/libSDL2-2.0.so.0 | build/device$(V)
	$(DEV_CC) -o $@ $(DEV_OBJ) $(DEV_LUA) build/zig/libmbedtls.a build/sdl2/libSDL2-2.0.so.0 -lm -lpthread \
		-Wl,--allow-shlib-undefined -s

build/obj-desktop-nh$(NHV) build/obj-device-nh$(NHV) build/desktop$(V) build/device$(V) build/lua-desktop build/lua-device:
	mkdir -p $@

# ---------------------------------------------------------------- game folder
# Fendeep, Trimhack's painted tileset (tools/tileset/fendeep.py; needs Pillow)
ifeq ($(NHV),5)
DUMPDEFS := -DTRIMHACK_NH5
else
DUMPDEFS := -DNOTPARMDECL -DDLB -DTRIMUI_GRAPHICS -DNOTTYGRAPHICS
endif
build/dumpdata-nh$(NHV): tools/tileset/dumpdata.c $(NH)/.hostdata
	$(CC) -O -std=gnu11 -w -I$(NH)/include $(addprefix -I,$(LUADIR)) $(DUMPDEFS) -o $@ $< $(NH)/src/monst.o $(NH)/src/objects.o

build/tiledata-nh$(NHV).txt: build/dumpdata-nh$(NHV)
	build/dumpdata-nh$(NHV) > $@

build/fendeep-nh$(NHV).bmp: build/tiledata-nh$(NHV).txt $(wildcard tools/tileset/*.py)
	cd tools/tileset && python3 fendeep.py ../../$(NH) ../../build/tiledata-nh$(NHV).txt ../../$@ ../../build/fendeep-nh$(NHV)-sheet.png

fendeep: build/fendeep-nh$(NHV).bmp

# Super-duper NetHack's models (package/superduper), packed for NetHack's tile list: the 3D view's file,
# and Lamplit's tiles drawn from them on this machine (tools/tileset/lamplit.c)
build/lamplit-nh5.3d: build/tiledata-nh5.txt package/superduper/models.sdm.gz tools/tileset/lamplit.py tools/tileset/tilenames.py
	python3 tools/tileset/lamplit.py $(NH) $< package/superduper/models.sdm.gz $@.tmp build/lamplit-nh5.txt
	mv $@.tmp $@
build/lamplit: tools/tileset/lamplit.c src/r3d.c src/r3d.h
	$(CC) -O2 -o $@ $< -lm
build/lamplit-nh5.bmp: build/lamplit build/lamplit-nh5.3d build/fendeep-nh5.bmp
	build/lamplit build/lamplit-nh5.3d build/lamplit-nh5.txt build/fendeep-nh5.bmp $@.tmp
	mv $@.tmp $@

# Fendeep's stone and ground, painted as the 3D view's surfaces
build/fendeep.3dt: tools/tileset/fendeep3d.py tools/tileset/sample_fae.py
	mkdir -p build && python3 $< $@.tmp
	mv $@.tmp $@

lamplit: $(LAMPLIT)

# the models again, from a checkout of Super-duper NetHack (tools/superduper/README.md)
superduper-models: build/tiledata-nh5.txt
	@test -n "$(SUPERDUPER)" || (echo "usage: make superduper-models SUPERDUPER=/path/to/super-duper-nethack" && exit 1)
	python3 tools/superduper/list.py $(NH) $< > build/superduper-list.json
	node tools/superduper/export.js "$(SUPERDUPER)/game/web" build/superduper-list.json package/superduper/models.sdm.gz

# DEST gets the game's read-only files (data, config, font, tiles, sounds, ambience)
gamefiles: $(FENDEEP_BMP) $(LAMPLIT)
	@test -n "$(DEST)" || (echo "usage: make gamefiles DEST=dir" && exit 1)
	mkdir -p $(DEST)/sounds $(DEST)/ambience
	cp package/sounds/*.wav package/sounds/CREDITS.txt package/sounds.txt $(DEST)/sounds/
	cp package/ambience/*.ogg $(DEST)/ambience/
	cp $(FENDEEP_BMP) $(DEST)/fendeep.bmp
ifeq ($(NHV),5)
	cp build/lamplit-nh5.bmp $(DEST)/lamplit.bmp
	cp build/lamplit-nh5.3d $(DEST)/lamplit.3d
	cp build/fendeep.3dt $(DEST)/fendeep.3dt
	cp package/superduper/LICENSE.txt $(DEST)/SuperDuper-LICENSE.txt
endif
	cp $(NH)/dat/nhdat $(NH)/dat/nhtiles.bmp $(addprefix $(NH)/dat/,$(DATNODLB)) $(DEST)/
	cp package/sysconf package/DejaVuSansMono.ttf package/DejaVu-LICENSE.txt package/cacert.pem $(DEST)/
	cp package/nethackrc $(DEST)/nethackrc.default

# a playable folder for the desktop build: the files above, plus what the
# game writes (on the device launch.sh makes these)
gamedir: gamefiles
	mkdir -p $(DEST)/save $(DEST)/dumplog
	test -f $(DEST)/.nethackrc || cp package/nethackrc $(DEST)/.nethackrc
	touch $(DEST)/perm $(DEST)/record $(DEST)/logfile $(DEST)/xlogfile

# ---------------------------------------------------------------- MustardOS package
package: build/device$(V)/$(APP) $(NH)/.hostdata
	rm -rf build/mux build/$(NAME)-mustardos.muxapp
	mkdir -p build/mux/$(NAME)/glyph
	$(MAKE) gamefiles DEST=build/mux/$(NAME)
	cp build/device$(V)/$(APP) package/launch.sh package/mux_launch.sh package/wake_screen.sh \
	   package/README.txt build/mux/$(NAME)/
	cp $(NH)/dat/license build/mux/$(NAME)/NetHack-LICENSE.txt
	cp $(MBED_DIR)/LICENSE build/mux/$(NAME)/LICENSE-mbedtls.txt # the binary carries Mbed TLS (the updater)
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

# the manual (docs/manual.md) as a PDF: needs markdown-it-py and Chrome or Chromium. Its commands, game menu
# and buttons are checked against the source first (manual-check: only that)
manual:
	python3 tools/manual.py --version $(VERSION) --out build/Trimhack-Manual.pdf
manual-check:
	python3 tools/manual.py --check

# the manual's picture of the game menu, which shows the version: a new game, then START. Commit it with a new version
SHOT := build/menu-shot
menu-shot: desktop
	rm -rf $(SHOT) && mkdir -p $(SHOT)
	$(MAKE) gamedir DEST=$(SHOT)
	cp build/desktop$(V)/$(APP) $(SHOT)/
	echo "A A START A A E A B B START wait:100 shot:menu" > $(SHOT)/play.txt
	cd $(SHOT) && HOME=$$PWD NETHACKDIR=$$PWD SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy TRIMHACK_WINDOWED=1 \
	   TRIMHACK_SCRIPT=play.txt timeout 60 ./$(APP)
	python3 -c "from PIL import Image; Image.open('$(SHOT)/menu.bmp').convert('RGB').quantize(256).save('docs/manual/menu.png')"

clean:
	rm -rf build/obj-desktop* build/obj-device* build/desktop* build/device* build/lua-* build/sdl2 build/mux build/*.muxapp

distclean:
	rm -rf build

.PHONY: version manual manual-check menu-shot all desktop device run audiotest fendeep lamplit superduper-models update-test update-game-test gamefiles gamedir gamedir-desktop package install clean distclean hostdata

# ****************************************************************************
# *  v32DOS -- GNU Makefile
# *
# *  The console build is driven by the transpiler-generated Make.sh (or
# *  Make.bat): running the step-1 transpiler without --no-build-scripts
# *  writes both scripts, and they carry the whole pipeline (transpile ->
# *  compile -> [optimize] -> assemble -> packrom) with all byproducts in
# *  obj/ and the final CARTs in bin/. This Makefile makes sure the scripts
# *  exist -- initializing them with v32c if they are missing -- calls the
# *  one that is there, and builds the host-side tools in tools/.
# *
# *  Targets:
# *    all       (default) the CARTs in bin/ and every tool in tools/
# *    full      everything: all, then V32BIOS with this V32DOS linked into it
# *              (bin/v32dos.v32, the tools and bin/V32BIOS.v32)
# *    cart      the console build only (via Make.sh / Make.bat)
# *    bios      V32BIOS (bios/), the whole chain: the modules and the cart, the
# *              ROM volume (the install set), the BIOS, this V32DOS linked in
# *              as the BIOS: boot device; the result is bios/bin/V32BIOS.v32
# *              and a copy in bin/. `make V32BIOS` is the same.
# *    bios-plain  only the BIOS, with the ROM volume and kernel as they were
# *              last made (no V32DOS rebuild)
# *    bios-install  build V32BIOS and copy it into the emulator's Bios
# *              directory ($(EMU)/Bios/V32BIOS.v32); bios-installOpt copies the
# *              optimized build (needs v32opt)
# *    bios-clean  clean the BIOS tree (clean does not touch it)
# *    version   show the V32DOS version (the one in v32dos.c) and stamp it
# *              everywhere it is written; `make version V=2026.10.22` (or
# *              V=today) sets it first. BV=1.01 does the same for V32BIOS.
# *    mods      the loadable modules (mod/*.c) rebuilt with tools/v32mod and
# *              baked into mod/modfiles.h, which the cart includes; needs
# *              v32c, compile and assemble in PATH. The generated header is
# *              kept in the tree, so `cart` works without this step until a
# *              module or mod/dosapi.h changes.
# *    tools     every tools/*.c, built into bin/ with the host compiler
# *    clean     remove bin/ obj/ put/ and any .zip files
# *    archive   a zip of the project; its paths are relative, so it
# *              extracts straight into the project base
# *    put       a put/ bundle for reloading the context library:
# *              Makefile as Makefile.txt, every .md file, all of tools/
# *
# *  The host compiler for tools is $(CC) (default: cc) with $(CFLAGS);
# *  override with e.g.  make CC=clang CFLAGS=-O2
# *  The emulator is $(EMU) (default /usr/local/Vircon32/Emulator);
# *  override with e.g.  make bios-install EMU=$$HOME/Vircon32/Emulator
# * ****************************************************************************

PROJECT    := v32dos
CART       := bin/$(PROJECT).v32

V32C       := v32c
V32C_FLAGS :=

CFLAGS     := -O2 -Wall -Wextra
ARCHIVE    := $(PROJECT)-project.zip

BIOS_DIR   := bios
EMU        ?= /usr/local/Vircon32/Emulator

# the V32DOS version: v32dos.c's DOS_VERSION is the single source (see `version`)
VERSION    := $(shell sed -n 's/^\#define[[:space:]]*DOS_VERSION[[:space:]]*"\(.*\)".*/\1/p' v32dos.c)

MOD_SRC  := $(wildcard mod/*.c) mod/dosapi.h mod/dosmod.h mod/bya_read.h mod/partok.h \
            mod/build.sh
SOURCES := v32dos.c $(wildcard src/*.c) $(wildcard *.wav) \
           $(wildcard mod/*.h)
TOOL_SRC := $(wildcard tools/*.c)
TOOLS    := $(TOOL_SRC:tools/%.c=bin/%)

.DEFAULT_GOAL := all
.PHONY: all full cart mods tools clean archive put bootsim version \
        bios V32BIOS bios-plain bios-install bios-installOpt bios-clean

all: cart tools

full: all bios

# V32BIOS: its own Makefile does the chain (and calls back here for the modules and the cart)
bios V32BIOS:
	$(MAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU)
	@mkdir -p bin
	cp -f $(BIOS_DIR)/bin/V32BIOS.v32 bin/V32BIOS.v32
	@echo "bin/V32BIOS.v32 written (V32DOS $(VERSION) linked in)"

bios-plain:
	$(MAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU) plain

bios-install: bios
	$(MAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU) install

bios-installOpt:
	$(MAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU) installOpt

bios-clean:
	$(MAKE) -C $(BIOS_DIR) clean

cart: $(CART)

# the modules, baked into the header the cart includes: the module tool
# first, then mod/build.sh (the cart rebuilds when the header changes)
mods: mod/modfiles.h obj/mod/SETUP.COM

mod/modfiles.h: $(MOD_SRC) tools/v32mod.c
	@mkdir -p bin
	$(CC) $(CFLAGS) -o bin/v32mod tools/v32mod.c
	sh mod/build.sh bin/v32mod

# mod/modfiles.h comes with the sources (and with patches), so it can be newer than the module
# files in obj/mod/ that V32BIOS's ROM volume is made from; when those are missing (after a
# clean, or in a fresh tree), build the modules again
obj/mod/SETUP.COM:
	@rm -f mod/modfiles.h
	$(MAKE) mod/modfiles.h

# the kernel for V32BIOS: the same sources built with -DV32DOS_ROMHOST (no modules baked in:
# B:\\DOS, the ROM volume, has them), assembled only (bios/tools/embedkernel.sh links it)
obj/rom/v32dos.asm: $(SOURCES)
	@mkdir -p obj/rom
	$(V32C) --no-build-scripts -DV32DOS_ROMHOST -o obj/rom/v32dos.c v32dos.c
	compile obj/rom/v32dos.c -o $@

# examples/bootsim.c: the BIOS's side of the boot sector (docs/BOOT.md), a
# cartridge to try against a card image:  V32SHOT_CARD=card.memc v32shot ...
bootsim: bin/bootsim.v32

bin/bootsim.v32: examples/bootsim.c
	@mkdir -p obj/bootsim bin
	$(V32C) --no-build-scripts -o obj/bootsim/bootsim.c examples/bootsim.c
	compile obj/bootsim/bootsim.c -o obj/bootsim/bootsim.asm
	assemble obj/bootsim/bootsim.asm -o obj/bootsim/bootsim.vbin
	packrom obj/bootsim/bootsim.xml -o bin/bootsim.v32

# The console build: call the existing script. If there is none, run the
# step-1 transpiler once -- it writes Make.sh and Make.bat -- then call
# the script it wrote.
$(CART): $(SOURCES)
	@mkdir -p obj bin
	@if [ -f Make.sh ]; then \
	    sh ./Make.sh; \
	elif [ -f Make.bat ]; then \
	    cmd //c Make.bat; \
	else \
	    echo "No Make.sh/Make.bat: initializing them with $(V32C)"; \
	    $(V32C) $(V32C_FLAGS) -o obj/$(PROJECT).c $(PROJECT).c || exit 1; \
	    if [ -f Make.sh ]; then \
	        sh ./Make.sh; \
	    elif [ -f Make.bat ]; then \
	        cmd //c Make.bat; \
	    else \
	        echo "ERROR: $(V32C) did not generate Make.sh/Make.bat"; \
	        exit 1; \
	    fi; \
	fi

# host tools: every tools/*.c becomes bin/<name>
tools: $(TOOLS)

bin/%: tools/%.c
	@mkdir -p bin
	$(CC) $(CFLAGS) -o $@ $<

# remove everything the build and the put target made; the generated
# Make.sh / Make.bat stay (the transpiler owns them)
clean:
	rm -rf bin obj put *.zip *.patch ../$(ARCHIVE)

# a source archive: obj/, bin/, put/ and other zips stay out, and the
# entries are relative, so it unpacks directly into the project base
archive: clean
	rm -f ../$(ARCHIVE)
	zip -r ../$(ARCHIVE) . -x 'obj/*' 'bin/*' 'put/*' 'bios/obj/*' 'bios/bin/*' 'bios/put/*' '.git/*' '*.zip'
	@echo "../$(ARCHIVE) written"

# the context-library reload bundle: Makefile as text, every .md file
# (outside tools/, which is copied whole), and all of tools/
put:
	@mkdir -p          put
	@cp    -v v32dos.c put/
	@cp    -v src/*.c  put/
	@cp    -v mod/*.c mod/*.h mod/build.sh put/
	@cp    -v Makefile put/Makefile.txt
	@cp    -v *.md     put/
	@cp    -v tools/*  put/
	@echo "put/ ready: Makefile.txt, every .md file, and all of tools/"

# Show the V32DOS version and stamp it everywhere it is written. The single source is
# `#define DOS_VERSION "..."` in v32dos.c; the places that repeat it (the example in
# mod/dosapi.h's comment) are rewritten from it. `make version V=2026.10.22` (or V=today)
# sets the source first. `make version BV=1.01` does the same for V32BIOS (bios/Makefile).
version:
ifneq ($(strip $(V)),)
	@v="$(V)"; [ "$$v" = today ] && v=$$(date +%Y.%m.%d); \
	sed "s/^\(#define[[:space:]]*DOS_VERSION[[:space:]]*\)\"[^\"]*\"/\1\"$$v\"/" v32dos.c > v32dos.c.tmp && mv v32dos.c.tmp v32dos.c; \
	echo "v32dos.c: DOS_VERSION is now $$v"
endif
	@v=$$(sed -n 's/^#define[[:space:]]*DOS_VERSION[[:space:]]*"\(.*\)".*/\1/p' v32dos.c); \
	sed "s|\(char \*dos_version;[[:space:]]*/\* \)\"[^\"]*\"|\1\"$$v\"|" mod/dosapi.h > mod/dosapi.h.tmp && mv mod/dosapi.h.tmp mod/dosapi.h; \
	echo "V32DOS $$v (mod/dosapi.h stamped)"
ifneq ($(strip $(BV)),)
	@$(MAKE) --no-print-directory -C $(BIOS_DIR) version V=$(BV)
else
	@$(MAKE) --no-print-directory -C $(BIOS_DIR) version
endif

# ****************************************************************************
# *  V32BIOS -- GNU Makefile
# *
# *  The BIOS build is v32cc -b
# *  (C -> assembly), v32as -b (assembly -> VBIN) and packrom; the byproducts are
# *  in obj/ and the final BIOS in bin/. Make.sh / Make.bat (hand-written) do the
# *  same without make.
# *
# *  With the V32DOS project beside it (DOS, default ..), the build is the whole
# *  chain: V32DOS's modules and cartridge, then the ROM volume (BIOS:, the
# *  install set: tools/stageromvol.py + tools/mkromvol.sh -> inc/romvol.inc),
# *  then the BIOS, then the V32DOS kernel linked into it (tools/embedkernel.sh).
# *  The tools it needs (v32cc, v32as, packrom, png2vircon, wav2vircon, a C
# *  compiler and python3) must be in the PATH (tools/env.sh, see ../README.md).
# *
# *  Targets:
# *    all         (default) the BIOS in bin/, with the ROM volume and the V32DOS
# *                kernel (the whole chain above)
# *    bios        the same, explicitly
# *    plain       only the BIOS with the ROM volume as it is in inc/romvol.inc and
# *                no V32DOS kernel (V32DOS project not needed; via Make.sh / Make.bat)
# *    dos         build V32DOS (mods + cartridge) in $(DOS)
# *    romvol      regenerate inc/romvol.inc from romvol/ and the V32DOS build
# *    clean       remove bin/ obj/ put/, the project .zip and the generated ROM volume
# *                (romvol/DOS, the three module files at its root, inc/romvol.inc: `make` makes them again)
# *    archive     a zip of the project; its paths are relative, so it
# *                extracts straight into the project base
# *    put         a put/ bundle for reloading the context library:
# *                Makefile as Makefile.txt, every source, header and .md
# *                file, and the test scripts and CARTs, all flat
# *    install     install normal build to the emulator's Bios directory ($(EMU)/Bios)
# *    installOpt  install optimized build to the same place
# *    version     show the V32BIOS version (inc/config.h BIOS_VERSION is the source) and
# *                stamp it into V32BIOS.c's #version; `make version V=1.01` sets it first
# *
# *  Output: one short line per step ("  CC      V32BIOS.c"), cut to the terminal width; `make V=1` (or V32DOS_VERBOSE=1, which
# *  the V32DOS Makefile sets for its `make V=1`) shows the full commands as before.
# *
# *  The emulator is $(EMU) (default /usr/local/Vircon32/Emulator); the V32DOS project is $(DOS).
# *
# *  Override the tools with e.g.  make V32CC=/opt/v32/v32cc
# *  and the V32DOS project's directory with   DOS=/path/to/V32DOS
# * ****************************************************************************

PROJECT      := V32BIOS
BIOS         := bin/$(PROJECT).v32

DOS          ?= ..
KASM         ?= $(DOS)/obj/rom/V32DOS.asm
MODDIR       ?= $(DOS)/obj/mod
EMU          ?= /usr/local/Vircon32/Emulator
WINDOW       ?= 393216
V32CC        ?= v32cc
V32AS        ?= v32as
NOBS         := $(shell $(V32CC) --help 2>&1 | grep -q -e --no-build-scripts && echo --no-build-scripts)

ARCHIVE      := $(PROJECT)-project.zip

SOURCES      := $(PROJECT).c $(wildcard src/*.c)
HEADERS      := $(wildcard inc/*.h inc/*.inc)
ASSETS       := $(wildcard assets/*)

# quiet or verbose (see the V32DOS Makefile): $(Q) hides a command's echo, $(call say,LABEL,text) prints the short line
ifneq ($(or $(filter 1,$(V)),$(V32DOS_VERBOSE)),)
Q    :=
NOPD :=
export V32DOS_VERBOSE := 1
else
Q    := @
NOPD := --no-print-directory
endif
SAYSH := $(wildcard $(DOS)/tools/say.sh)
say    = $(if $(SAYSH),@sh $(SAYSH) $(1) '$(2)',@$(if $(V32DOS_VERBOSE),:,printf '  %-7s %s\n' $(1) '$(2)'))
SUBMAKE = $(strip $(MAKE) $(NOPD))

.DEFAULT_GOAL := all
.PHONY: all bios bios-with-kernel plain dos romvol clean archive put install installOpt version

all: bios

# the steps in order (a recipe, not prerequisites, so that make -j cannot reorder them)
bios:
	$(Q)$(SUBMAKE) dos
	$(Q)$(SUBMAKE) romvol
	$(Q)$(SUBMAKE) embed

# the same, with a kernel and modules already made (the root Makefile's bios-opt gives KASM and MODDIR)
bios-with-kernel:
	$(Q)$(SUBMAKE) romvol
	$(Q)$(SUBMAKE) embed

# V32DOS: its modules (baked into mod/modfiles.h) and the cartridge; its Makefile
# decides what is out of date
dos:
	$(call say,MAKE,V32DOS: mods cart kernel)
	$(Q)$(SUBMAKE) -C $(DOS) mods cart obj/rom/V32DOS.asm

# the ROM volume: romvol/ is filled with the install set from the V32DOS build, and
# packed into inc/romvol.inc (CONFIG.SYS and AUTOEXEC.BAT in romvol/ are hand-written)
romvol: inc/sounds.h
	$(call say,ROMVOL,stage romvol/)
	$(Q)V32DOS_MODDIR=$(MODDIR) python3 tools/stageromvol.py $(DOS)
	$(call say,ROMVOL,pack inc/romvol.inc)
	$(Q)V32DOS_TOOLS=$(DOS)/tools sh tools/mkromvol.sh

# the BIOS alone
plain: $(BIOS)

# ...and V32DOS linked into it: the BIOS: boot device
embed: $(BIOS)
	$(call say,LINK,kernel into $(BIOS))
	$(Q)V32DOS_TOOLS=$(DOS)/tools sh tools/embedkernel.sh $(KASM) $(WINDOW)

# The BIOS build: v32cc -b -> v32as -b -> packrom. V32BIOS is plain C (it used to be C++ and went through v32c++). Signed >> is
# arithmetic, as C says. The ROM definition (obj/V32BIOS.xml) is written by v32as --rom-xml from assets/resources.inc (v32as 20261109
# and later), with the converted file names. The debug files (-g) are the C-line map v32sim reads; v32as runs in obj/ so the asm
# file's name matches.
$(BIOS): $(SOURCES) $(HEADERS) $(ASSETS) assets/resources.inc
	@mkdir -p obj bin
	$(call say,CC,$(PROJECT).c -> obj/$(PROJECT).asm)
	$(Q)$(V32CC) -b --null 0 -g -I . $(NOBS) -o obj/$(PROJECT).asm $(PROJECT).c
	$(call say,AS,obj/$(PROJECT).asm)
	$(Q)cd obj && $(V32AS) -b -g --map $(PROJECT).asm.debug --rom-xml $(PROJECT).xml -o $(PROJECT).vbin $(PROJECT).asm ../assets/resources.inc
	$(call say,PACK,$@)
	$(Q)png2vircon assets/BiosTexture.png -o obj/BiosTexture.vtex
	$(Q)wav2vircon assets/BiosSound.wav -o obj/BiosSound.vsnd
	$(Q)packrom obj/$(PROJECT).xml -o $@

# the BIOS sound (the stock chime and the cells appended to it) and the header with their
# positions are generated, deterministically
assets/BiosSound.wav inc/sounds.h: tools/mksound.py ../tools/mkhdd.py assets/BiosSound.stock.wav
	python3 tools/mksound.py

# remove everything the build and the put target made; Make.sh / Make.bat stay
clean:
	$(call say,CLEAN,bin obj put romvol/DOS inc/romvol.inc ...)
	$(Q)rm -rf bin obj put Make.sh Make.bat *.zip ../$(ARCHIVE)
	$(Q)rm -rf romvol/DOS romvol/SETUP.COM romvol/BYTEADDR.SYS romvol/SPACESAVE.SYS inc/romvol.inc

# a source archive: obj/, bin/, put/ and other zips stay out, and the
# entries are relative, so it unpacks directly into the project base
archive: clean
	rm -f ../$(ARCHIVE)
	zip -r ../$(ARCHIVE) . -x 'obj/*' 'bin/*' 'put/*' '.git/*' '*.zip'
	@echo "../$(ARCHIVE) written"

# the context-library reload bundle: Makefile as text, every source, header
# and .md file, and the tests (tests/README.md would clash with README.md,
# so it goes in as tests-README.md). Everything lands flat in put/.
put:
	@mkdir -p              put
	@cp -v $(PROJECT).c  put/
	@cp -v src/*.c       put/
	@cp -v inc/*.h inc/*.inc put/
	@cp -v Makefile        put/Makefile.txt
	@cp -v *.md docs/*.md  put/
	@cp -v tests/README.md put/tests-README.md
	@cp -v tests/scripts/* put/
	@cp -v tests/carts/*.c put/
	@echo "put/ ready: Makefile.txt, sources, headers, .md files and tests"

install:
	@cp -v bin/V32BIOS.v32 $(EMU)/Bios/

installOpt:
	@cp -v bin/V32BIOSOpt.v32 $(EMU)/Bios/V32BIOS.v32

# the V32BIOS version: BIOS_VERSION in inc/config.h is the single source; V32BIOS.c's
# `#version` (the cartridge header's) is stamped from it. `make version V=1.01` sets it first; `D=2026.11.05` sets BIOS_DATE and the date in BIOS_ID_STRING.
version:
ifneq ($(strip $(V)),)
	@echo "$(V)" | grep -Eq '^[0-9]+\.[0-9]+$$' || { echo "make version: V must be MAJOR.MINOR (digits and one dot: packrom rejects anything else, e.g. 1.02-dev)"; exit 1; }
	@sed "s/^\(#define[[:space:]]*BIOS_VERSION[[:space:]]*\)\"[^\"]*\"/\1\"$(V)\"/" inc/config.h > inc/config.h.tmp && mv inc/config.h.tmp inc/config.h
	@echo "inc/config.h: BIOS_VERSION is now $(V)"
endif
ifneq ($(strip $(D)),)
	@sed -e "s/^\(#define[[:space:]]*BIOS_DATE[[:space:]]*\)\"[^\"]*\"/\1\"$(D)\"/" \
	     -e "s/^\(#define[[:space:]]*BIOS_ID_STRING[[:space:]]*\)\"[0-9.]*-/\1\"$(D)-/" inc/config.h > inc/config.h.tmp && mv inc/config.h.tmp inc/config.h
	@echo "inc/config.h: BIOS_DATE is now $(D)"
endif
	@v=$$(sed -n 's/^#define[[:space:]]*BIOS_VERSION[[:space:]]*"\(.*\)".*/\1/p' inc/config.h); \
	sed "s/^\(#version[[:space:]]*\).*/\1$$v/" $(PROJECT).c > $(PROJECT).c.tmp && mv $(PROJECT).c.tmp $(PROJECT).c; \
	sed "s/^\(%version[[:space:]]*\).*/\1$$v/" assets/resources.inc > assets/resources.inc.tmp && mv assets/resources.inc.tmp assets/resources.inc; \
	echo "V32BIOS $$v (V32BIOS.c stamped)"

# ****************************************************************************
# *  V32BIOS -- GNU Makefile
# *
# *  The BIOS build is v32c++ (V32BIOS is C++: C++ -> Vircon32 C), then v32cc -b
# *  (C -> assembly), v32as -b (assembly -> VBIN) and packrom; the byproducts are
# *  in obj/ and the final BIOS in bin/. Make.sh / Make.bat (hand-written) do the
# *  same without make.
# *
# *  With the V32DOS project beside it (DOS, default ..), the build is the whole
# *  chain: V32DOS's modules and cartridge, then the ROM volume (BIOS:, the
# *  install set: tools/stageromvol.py + tools/mkromvol.sh -> inc/romvol.inc),
# *  then the BIOS, then the V32DOS kernel linked into it (tools/embedkernel.sh).
# *  The tools it needs (v32c++, v32cc, v32as, packrom, png2vircon, wav2vircon, a C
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
# *    version     show the V32BIOS version (inc/config.hpp BIOS_VERSION is the source) and
# *                stamp it into V32BIOS.cpp's #version; `make version V=1.01` sets it first
# *
# *  The emulator is $(EMU) (default /usr/local/Vircon32/Emulator); the V32DOS project is $(DOS).
# *
# *  The transpiler is $(V32CXX); override with e.g.  make V32CXX=/opt/v32/v32c++
# *  and the V32DOS project's directory with   DOS=/path/to/v32dos
# * ****************************************************************************

PROJECT      := V32BIOS
BIOS         := bin/$(PROJECT).v32

DOS          ?= ..
EMU          ?= /usr/local/Vircon32/Emulator
WINDOW       ?= 393216
V32CXX       ?= v32c++
V32CC        ?= v32cc
V32AS        ?= v32as

ARCHIVE      := $(PROJECT)-project.zip

SOURCES      := $(PROJECT).cpp $(wildcard src/*.cpp)
HEADERS      := $(wildcard inc/*.hpp inc/*.inc)
ASSETS       := $(wildcard assets/*)

.DEFAULT_GOAL := all
.PHONY: all bios plain dos romvol clean archive put install installOpt version

all: bios

# the steps in order (a recipe, not prerequisites, so that make -j cannot reorder them)
bios:
	$(MAKE) dos
	$(MAKE) romvol
	$(MAKE) embed

# V32DOS: its modules (baked into mod/modfiles.h) and the cartridge; its Makefile
# decides what is out of date
dos:
	$(MAKE) -C $(DOS) mods cart obj/rom/v32dos.asm

# the ROM volume: romvol/ is filled with the install set from the V32DOS build, and
# packed into inc/romvol.inc (CONFIG.SYS and AUTOEXEC.BAT in romvol/ are hand-written)
romvol: inc/sounds.hpp
	python3 tools/stageromvol.py $(DOS)
	V32DOS_TOOLS=$(DOS)/tools sh tools/mkromvol.sh

# the BIOS alone
plain: $(BIOS)

# ...and V32DOS linked into it: the BIOS: boot device
embed: $(BIOS)
	V32DOS_TOOLS=$(DOS)/tools sh tools/embedkernel.sh $(DOS)/obj/rom/v32dos.asm $(WINDOW)

# The BIOS build: v32c++ -> v32cc -b -> v32as -b -> packrom. (--no-signed-shift: v32cc does signed >> itself,
# arithmetically; the sequence v32c++ would write assumes the stock logical shift and would be wrong twice over.) v32c++ also writes the ROM
# definition (obj/V32BIOS.xml: the texture and the sound, #define'd as ids in the C). The debug
# files (-g) are the C-line map v32sim reads; v32as runs in obj/ so the asm file's name matches.
$(BIOS): $(SOURCES) $(HEADERS) $(ASSETS)
	@mkdir -p obj bin
	$(V32CXX) -b --no-build-scripts --no-signed-shift -o obj/$(PROJECT).c $(PROJECT).cpp
	$(V32CC) -b --null 0 -g -o obj/$(PROJECT).asm obj/$(PROJECT).c
	cd obj && $(V32AS) -b -g --map $(PROJECT).asm.debug -o $(PROJECT).vbin $(PROJECT).asm
	png2vircon assets/BiosTexture.png -o obj/BiosTexture.vtex
	wav2vircon assets/BiosSound.wav -o obj/BiosSound.vsnd
	packrom obj/$(PROJECT).xml -o $@

# the BIOS sound (the stock chime and the cells appended to it) and the header with their
# positions are generated, deterministically
assets/BiosSound.wav inc/sounds.hpp: tools/mksound.py assets/BiosSound.stock.wav
	python3 tools/mksound.py

# remove everything the build and the put target made; Make.sh / Make.bat stay
clean:
	rm -rf bin obj put *.zip ../$(ARCHIVE)
	rm -rf romvol/DOS romvol/SETUP.COM romvol/BYTEADDR.SYS romvol/SPACESAVE.SYS inc/romvol.inc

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
	@cp -v $(PROJECT).cpp  put/
	@cp -v src/*.cpp       put/
	@cp -v inc/*.hpp inc/*.inc put/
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

# the V32BIOS version: BIOS_VERSION in inc/config.hpp is the single source; V32BIOS.cpp's
# `#version` (the cartridge header's) is stamped from it. `make version V=1.01` sets it first.
version:
ifneq ($(strip $(V)),)
	@sed "s/^\(#define[[:space:]]*BIOS_VERSION[[:space:]]*\)\"[^\"]*\"/\1\"$(V)\"/" inc/config.hpp > inc/config.hpp.tmp && mv inc/config.hpp.tmp inc/config.hpp
	@echo "inc/config.hpp: BIOS_VERSION is now $(V)"
endif
	@v=$$(sed -n 's/^#define[[:space:]]*BIOS_VERSION[[:space:]]*"\(.*\)".*/\1/p' inc/config.hpp); \
	sed "s/^\(#version[[:space:]]*\)[0-9.]*/\1$$v/" $(PROJECT).cpp > $(PROJECT).cpp.tmp && mv $(PROJECT).cpp.tmp $(PROJECT).cpp; \
	echo "V32BIOS $$v (V32BIOS.cpp stamped)"

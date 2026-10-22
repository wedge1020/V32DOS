# ****************************************************************************
# *  V32BIOS -- GNU Makefile
# *
# *  The BIOS  build is  driven by  the transpiler-generated  Make.sh (or
# *  Make.bat):  running v32c++  without  --no-build-scripts writes  both
# *  scripts, and they carry the  whole pipeline (transpile -> compile ->
# *  assemble -> packrom) with all byproducts  in obj/ and the final BIOS
# *  in bin/. This Makefile makes  sure the scripts exist -- initializing
# *  them with v32c++  if they are missing  -- and calls the  one that is
# *  there.
# *
# *  With the V32DOS project beside it (DOS, default ..), the build is the whole
# *  chain: V32DOS's modules and cartridge, then the ROM volume (BIOS:, the
# *  install set: tools/stageromvol.py + tools/mkromvol.sh -> inc/romvol.inc),
# *  then the BIOS, then the V32DOS kernel linked into it (tools/embedkernel.sh).
# *  The tools it needs (v32c, v32c++, compile, assemble, packrom, a C compiler
# *  and python3) must be in the PATH.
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
# *  The transpiler is $(V32CXX) with $(V32CXX_FLAGS) (used only to create
# *  the build scripts when they are missing); override with e.g.
# *    make V32CXX=/opt/v32/v32c++ V32CXX_FLAGS="-b --other"
# *  and the V32DOS project's directory with   =/path/to/v32dos"
# * ****************************************************************************

PROJECT      := V32BIOS
BIOS         := bin/$(PROJECT).v32

DOS          ?= ..
EMU          ?= /usr/local/Vircon32/Emulator
WINDOW       ?= 393216
V32CXX       := v32c++
V32CXX_FLAGS := -b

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

# The BIOS build: call the existing script. If there is none, run the
# transpiler once -- it writes Make.sh and Make.bat -- then call the script
# it wrote.
$(BIOS): $(SOURCES) $(HEADERS) $(ASSETS)
	@mkdir -p obj bin
	@if [ -f Make.sh ]; then \
	    sh ./Make.sh; \
	elif [ -f Make.bat ]; then \
	    cmd //c Make.bat; \
	else \
	    echo "No Make.sh/Make.bat: initializing them with $(V32CXX)"; \
	    $(V32CXX) $(V32CXX_FLAGS) -o obj/$(PROJECT).c $(PROJECT).cpp || exit 1; \
	    if [ -f Make.sh ]; then \
	        sh ./Make.sh; \
	    elif [ -f Make.bat ]; then \
	        cmd //c Make.bat; \
	    else \
	        echo "ERROR: $(V32CXX) did not generate Make.sh/Make.bat"; \
	        exit 1; \
	    fi; \
	fi

# the BIOS sound (the stock chime and the cells appended to it) and the header with their
# positions are generated, deterministically
assets/BiosSound.wav inc/sounds.hpp: tools/mksound.py assets/BiosSound.stock.wav
	python3 tools/mksound.py

# remove everything the build and the put target made; the generated
# Make.sh / Make.bat stay (the transpiler owns them)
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

# ****************************************************************************
# *  v32DOS -- GNU Makefile
# *
# *  The console build is  v32cc (C -> assembly) -> v32as (assembly -> VBIN) ->
# *  packrom (tools/mkrom.sh), with all byproducts in obj/ and the final CART in
# *  bin/. (The stock `compile`/`assemble` and the v32c++ transpiler are not
# *  used any more, for V32DOS or for V32BIOS, which is plain C since 2026-10-25:
# *  see bios/Makefile.) Make.sh / Make.bat do the same without make.
# *  This Makefile also builds the host-side tools in tools/.
# *
# *  Targets:
# *    all       (default) the CARTs in bin/ and every tool in tools/
# *    full      everything: all, then V32BIOS with this V32DOS linked into it
# *              (bin/V32DOS.v32, the tools and bin/V32BIOS.v32)
# *    cart      the console build only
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
# *    version   show the V32DOS version (the one in V32DOS.c) and stamp it
# *              everywhere it is written; `make version VERSION=20261123-dev`
# *              (or V=today, V=2026.10.22) sets it first. BV=1.01 does the
# *              same for V32BIOS.
# *    mods      the loadable modules (mod/*.c) rebuilt with tools/v32mod and
# *              baked into mod/modfiles.h, which the cart includes; needs
# *              v32cc and v32as in PATH. The generated header is
# *              kept in the tree, so `cart` works without this step until a
# *              module or mod/dosapi.h changes.
# *    cc        CC.COM, the C compiler on the console (mod/buildcc.sh: v32cc's
# *              own sources from the bootstrap, as a module), baked into
# *              mod/ccfiles.h (C:\DOS\CC.COM, C:\INC); see docs/CC.md
# *    tools     every tools/*.c, built into bin/ with the host compiler
# *    clean     remove bin/ obj/ put/, toolchain/, any .zip files here and
# *              ../V32DOS-project-*.zip
# *    archive   ../V32DOS-project-YYYYMMDD.zip (the date of the version); its
# *              paths are relative, so it extracts straight into the project base
# *    install, sysinstall (uninstall, sysuninstall)  tools and cartridges to
# *              ~/bin, ~/share/V32DOS  /  $(PREFIX)/bin, share/V32DOS
# *    put       a put/ bundle for reloading the context library:
# *              Makefile as Makefile.txt, every .md file, all of tools/
# *
# *  Output: each build step is one short line ("  CC      mod/defrag.c", "  AS      obj/V32DOS.asm"), cut to the terminal
# *  width (80 at most; tools/cols.sh). `make V=1` (or V32DOS_VERBOSE=1) shows the full commands as before, here and in bios/ and the
# *  scripts it runs. (`make version V=...` is the version target's own V.)
# *
# *  v32sim (running, testing, profiling, debugging) is in the bootstrap archive (toolchain/v32sim); V32SIM_HOME optionally names a
# *  live checkout instead (tools/bootstrap.sh, tools/simtools.sh, tests/).
# *
# *  The host compiler for tools is $(CC) (default: cc) with $(CFLAGS);
# *  override with e.g.  make CC=clang CFLAGS=-O2
# *  The emulator is $(EMU) (default /usr/local/Vircon32/Emulator);
# *  override with e.g.  make bios-install EMU=$$HOME/Vircon32/Emulator
# * ****************************************************************************

PROJECT    := V32DOS
CART       := bin/$(PROJECT).v32

# the toolchain (see tools/env.sh, which `make bootstrap` prepares): v32cc, v32as, packrom, wav2vircon
V32CC      ?= v32cc
V32AS      ?= v32as
# V32DOS is written with 0 as the null pointer (v32cc's default, like the stock compiler's, is -1)
# the ROM definitions of the cartridges come from v32as (--rom-xml, 20261109 and later) and assets/resources.inc (%title, %version, %sound);
# v32cc is told not to write build scripts. ROMXML is what the older way (bootsim: v32cc --rom-xml, tools/mkrom.sh without a resource list) needs.
ROMXML   := $(shell $(V32CC) --help 2>&1 | grep -q -e --rom-xml-ext && echo --rom-xml-ext) $(shell $(V32CC) --help 2>&1 | grep -q -e --no-build-scripts && echo --no-build-scripts)
NOBS     := $(shell $(V32CC) --help 2>&1 | grep -q -e --no-build-scripts && echo --no-build-scripts)
RESINC   := assets/resources.inc
HAVEROMXML := $(shell $(V32AS) --help 2>&1 | grep -q -e --rom-xml && echo yes)
# --hosted: the terminal, printf, malloc and the on-screen keyboard come from v32cc's own libc (<v32term.h>)
CCFLAGS    := --null 0 --hosted -I .
# the kernel's heap: MALLOC=tlsf builds it with v32cc's TLSF allocator (--malloc=tlsf, v32cc 20261213); HEAPCHECK=1 does too, and turns on
# its checks: a bad free (twice, not a block) or a broken heap is printed on the screen (V32DOS.c heap_audit), so tests/run.sh catches it;
# HEAPCHECK=2 also poisons freed blocks to catch writes after free (too slow for tests/run.sh: by hand).
# Both are off by default: with the few blocks V32DOS keeps, the default allocator is about 1.5% faster (docs/BUILD.md).
ifneq ($(HEAPCHECK),)
MALLOC     := tlsf
CCFLAGS    += -DV32DOS_HEAPCHECK=$(HEAPCHECK)
endif
ifneq ($(MALLOC),)
CCFLAGS    += --malloc=$(MALLOC)
endif

CFLAGS     := -O2 -Wall -Wextra
# the source archive is written beside the project: ../V32DOS-project-YYYYMMDD.zip, the date being the version's
# (20261123-dev, 2026.11.23 -> 20261123; a version with no date in it: today)
ARCHDATE   := $(or $(shell echo '$(VERSION)' | sed -n 's/^\([0-9]\{4\}\)\.\{0,1\}\([0-9]\{2\}\)\.\{0,1\}\([0-9]\{2\}\).*/\1\2\3/p'),$(shell date +%Y%m%d))
ARCHIVE    := $(PROJECT)-project-$(ARCHDATE).zip

# optimized builds (make opt, make bios-opt): v32opt on the assembly, at $(OPT) (-O1 -O2 -O3 -Os)
V32OPT     ?= v32opt
OPT        ?= -O2
OPTCART    := bin/$(PROJECT)Opt.v32
# v32cc 20261027 and later writes hints for v32opt (docs/HINTS.md) with -O1..-O3 (same code, ;@ comments only); the optimized
# builds give it the level of $(OPT) (-Os counts as -O2). `make opt NOHINTS=1` leaves them out, to compare.
HAVEHINTS  := $(shell $(V32CC) --help 2>&1 | grep -q -e --emit-hints && echo yes)
CCOPT      := $(if $(and $(HAVEHINTS),$(NOHINTS)),,$(if $(HAVEHINTS),$(patsubst -Os,-O2,$(OPT))))
ifneq ($(NOHINTS),)
export V32MOD_NOHINTS := 1
endif

BIOS_DIR   := bios
EMU        ?= /usr/local/Vircon32/Emulator

# the V32DOS version: V32DOS.c's DOS_VERSION is the single source (see `version`)
VERSION    := $(shell sed -n 's/^\#define[[:space:]]*DOS_VERSION[[:space:]]*"\(.*\)".*/\1/p' V32DOS.c)

# (not the headers mod/build.sh and mod/buildcc.sh write: modnone.h, always newer than modfiles.h, rebuilt the modules twice)
MOD_GEN  := mod/modfiles.h mod/modnone.h mod/ccfiles.h
MOD_SRC  := $(wildcard mod/*.c) $(filter-out $(MOD_GEN),$(wildcard mod/*.h)) mod/build.sh
# the tool chain is a prerequisite too: a new bootstrap (make bootstrap) rebuilds the kernel, the modules and CC.COM even when no V32DOS
# file changed (before 20261125b the headers shipped in the project zip were kept, and CC.COM could be an older v32cc's)
TC_BIN   := $(wildcard toolchain/bin/v32cc toolchain/bin/v32as)
SOURCES := V32DOS.c $(wildcard src/*.c) $(wildcard *.wav) \
           $(wildcard mod/*.h) mod/ccfiles.h $(TC_BIN)
TOOL_SRC := $(wildcard tools/*.c)
TOOLS    := $(TOOL_SRC:tools/%.c=bin/%)

# quiet or verbose: $(Q) in front of a command hides its echo, $(call say,LABEL,text) prints the short line (tools/say.sh, which
# prints nothing when V32DOS_VERBOSE is set: then make shows the commands). The variable goes down to bios/ and to the scripts.
ifneq ($(or $(filter 1,$(V)),$(V32DOS_VERBOSE)),)
Q    :=
NOPD :=
export V32DOS_VERBOSE := 1
else
Q    := @
NOPD := --no-print-directory
endif
say   = @sh tools/say.sh $(1) '$(2)'
SUBMAKE = $(strip $(MAKE) $(NOPD))

.DEFAULT_GOAL := all
.PHONY: cc games games-clean all full cart mods tools clean archive put bootsim version bootstrap \
        opt mods-opt bios-opt bios V32BIOS bios-plain bios-install bios-installOpt bios-clean \
        install uninstall sysinstall sysuninstall

all: cart tools

full: all bios

# V32BIOS: its own Makefile does the chain (and calls back here for the modules and the cart)
bios V32BIOS:
	$(call say,MAKE,bios/)
	$(Q)$(SUBMAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU)
	@mkdir -p bin
	$(Q)cp -f $(BIOS_DIR)/bin/V32BIOS.v32 bin/V32BIOS.v32
	@echo "bin/V32BIOS.v32 written (V32DOS $(VERSION) linked in)"

bios-plain:
	$(call say,MAKE,bios/ plain)
	$(Q)$(SUBMAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU) plain

# the optimized V32BIOS (bin/V32BIOSOpt.v32): the same, with the kernel and the modules run through v32opt
bios-opt: mods-opt obj/rom/V32DOSO.asm
	$(call say,MAKE,bios/ bios-with-kernel)
	$(Q)$(SUBMAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU) KASM=$(CURDIR)/obj/rom/V32DOSO.asm MODDIR=$(CURDIR)/obj/modO bios-with-kernel
	@mkdir -p bin
	$(Q)cp -f $(BIOS_DIR)/bin/V32BIOS.v32 bin/V32BIOSOpt.v32
	@echo "bin/V32BIOSOpt.v32 written (V32DOS $(VERSION) linked in, optimized $(OPT))"
	@echo "(bios/bin/V32BIOS.v32 is the optimized one now: make bios for the plain one)"

bios-install: bios
	$(Q)$(SUBMAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU) install

bios-installOpt:
	$(Q)$(SUBMAKE) -C $(BIOS_DIR) DOS=$(CURDIR) EMU=$(EMU) installOpt

bios-clean:
	$(Q)$(SUBMAKE) -C $(BIOS_DIR) clean

cart: $(CART)

# the modules, baked into the header the cart includes: the module tool
# first, then mod/build.sh (the cart rebuilds when the header changes)
mods: mod/modfiles.h obj/mod/SETUP.COM

mod/modfiles.h: $(MOD_SRC) tools/v32mod.c $(TC_BIN)
	@mkdir -p bin
	$(call say,HOSTCC,bin/v32mod)
	$(Q)$(CC) $(CFLAGS) -o bin/v32mod tools/v32mod.c
	$(call say,MODS,mod/*.c -> mod/modfiles.h)
	$(Q)sh mod/build.sh bin/v32mod

# the C compiler (docs/CC.md): CC.COM is v32cc itself (toolchain/src/v32cc, unmodified) with its libc and mod/cc.c, built
# as a module by mod/buildcc.sh and baked, with the two headers of C:\INC, into mod/ccfiles.h, which the cart includes.
# It needs the compiler's sources, so the bootstrap ($(V32CC_SRC)); the header is kept in the tree like mod/modfiles.h.
V32CC_SRC ?= toolchain/src/v32cc
cc: mod/ccfiles.h

mod/ccfiles.h: $(TC_BIN) $(wildcard mod/inc/*.h) $(wildcard $(V32CC_SRC)/src/*.[ch] toolchain/src/v32as/src/*.[ch]) mod/cc.c mod/buildcc.sh mod/buildvas.sh mod/dosapi.h mod/dosmod.h tools/v32mod.c tools/v32pack.c mod/hello.c mod/ver.c mod/cls.c tests/reloc.c examples/api.c
	@test -d $(V32CC_SRC)/src || { echo "$(V32CC_SRC)/src is missing (make bootstrap): keeping mod/ccfiles.h as it is"; test -f $@ && touch $@; }
	@if test -d $(V32CC_SRC)/src; then sh tools/say.sh MODS "CC.COM, V32AS.COM -> mod/ccfiles.h"; sh tools/modrun.sh sh mod/buildcc.sh; fi

# story files (not distributed: tools/getzork.sh fetches them into games/): packed into mod/gamefiles.h, which the
# cart includes. Without games/ZORK1.Z3 the header is the empty one that ships. `make games-clean` empties it again.
games: bin/v32pack
	@test -f games/ZORK1.Z3 || { echo "games/ZORK1.Z3 is missing: sh tools/getzork.sh"; exit 1; }
	bin/v32pack game_zork1 games/ZORK1.Z3 mod/gamefiles.h
	@echo "the story is in mod/gamefiles.h: make the cartridge again (C:\\GAMES\\ZORK1.Z3)"

games-clean:
	sh tools/getzork.sh --remove

# the same modules, optimized, in obj/modO/ (the plain ones stay)
mods-opt: obj/modO/SETUP.COM

obj/modO/SETUP.COM: $(MOD_SRC) tools/v32mod.c
	@command -v $(V32OPT) >/dev/null || { echo "$(V32OPT) not found (it is part of the bootstrap: make bootstrap, . tools/env.sh)"; exit 1; }
	@mkdir -p bin
	$(call say,HOSTCC,bin/v32mod)
	$(Q)$(CC) $(CFLAGS) -o bin/v32mod tools/v32mod.c
	$(call say,MODS,mod/*.c -> obj/modO/ (v32opt $(OPT)))
	$(Q)MODOPT=$(OPT) MODDIR=obj/modO MODHDR=obj/modO/modfiles.h sh mod/build.sh bin/v32mod

# mod/modfiles.h comes with the sources (and with patches), so it can be newer than the module
# files in obj/mod/ that V32BIOS's ROM volume is made from; when those are missing (after a
# clean, or in a fresh tree), build the modules again
obj/mod/SETUP.COM:
	@rm -f mod/modfiles.h
	$(Q)$(SUBMAKE) mod/modfiles.h

# the kernel for V32BIOS: the same sources built with -DV32DOS_ROMHOST (no modules baked in:
# B:\\DOS, the ROM volume, has them), assembled only (bios/tools/embedkernel.sh links it)
obj/rom/V32DOS.asm: $(SOURCES)
	@mkdir -p obj/rom
	$(call say,CC,V32DOS.c -> $@ (ROMHOST))
	$(Q)$(V32CC) $(CCFLAGS) -DV32DOS_ROMHOST -o $@ V32DOS.c

obj/rom/V32DOSO.asm: $(SOURCES) obj/modO/SETUP.COM
	@mkdir -p obj/rom
	$(call say,CC,V32DOS.c -> obj/rom/V32DOSR.asm (ROMHOST))
	$(Q)$(V32CC) $(CCFLAGS) $(CCOPT) -DV32DOS_ROMHOST -o obj/rom/V32DOSR.asm V32DOS.c
	$(call say,OPT,$@)
	$(Q)$(V32OPT) $(OPT) obj/rom/V32DOSR.asm -o $@

# the optimized cartridge: the same source, the optimized modules, v32opt on the assembly. v32cc's
# line map does not fit the optimized code, so obj/V32DOSOpt.vbin.debug keeps only the labels (v32as -g
# finds them), plus dos_print_prompt, which tests/run.sh waits for
opt: $(OPTCART)

$(OPTCART): $(SOURCES) $(RESINC) obj/modO/SETUP.COM
	@command -v $(V32OPT) >/dev/null || { echo "$(V32OPT) not found (it is part of the bootstrap)"; exit 1; }
	@test -n "$(HAVEROMXML)" || { echo "$(V32AS) has no --rom-xml (v32as 20261109 or later is needed for the ROM definition)"; exit 1; }
	@mkdir -p obj/optraw bin
	@# the modules first (mod/buildcc.sh rewrites mod/ccfiles.h, which V32DOS.c includes): see $(CART)
	@test -f obj/mod/SETUP.COM || $(SUBMAKE) obj/mod/SETUP.COM
	@test -f obj/mod/CC.COM || ! test -d $(V32CC_SRC)/src || { sh tools/say.sh MODS "CC.COM, V32AS.COM (for the C: volume)"; sh tools/modrun.sh sh mod/buildcc.sh; }
	$(call say,CC,$(PROJECT).c -> obj/optraw/$(PROJECT)Opt.asm)
	$(Q)$(V32CC) $(CCFLAGS) $(CCOPT) -g -DV32DOS_OPTMODS $(NOBS) -o obj/optraw/$(PROJECT)Opt.asm $(PROJECT).c
	@cp obj/optraw/$(PROJECT)Opt.asm.sym obj/$(PROJECT)Opt.asm.sym
	$(call say,OPT,obj/$(PROJECT)Opt.asm)
	$(Q)$(V32OPT) $(OPT) obj/optraw/$(PROJECT)Opt.asm -o obj/$(PROJECT)Opt.asm
	@# C: for the kernel inside V32BIOS: a data volume at the very end of the program ROM (tools/mkcartvol.sh, src/fs.c dfs_mount_cartrom)
	$(Q)if [ -f obj/mod/CC.COM ] && [ -f obj/mod/SETUP.COM ] && command -v python3 >/dev/null; then \
	    sh tools/say.sh DATA "C: volume -> obj/cartvolO.bin"; MODDIR=obj/modO sh tools/mkcartvol.sh obj/cartvolO.bin && printf '\n; the data volume: C: for V32DOS inside V32BIOS\ndatafile "cartvolO.bin"\n' >> obj/$(PROJECT)Opt.asm; \
	else echo "(no C: volume appended to the cartridge: make mods and make cc first, and python3 is needed)"; fi
	$(call say,AS,obj/$(PROJECT)Opt.asm)
	$(Q)cd obj && $(V32AS) -g --rom-xml $(PROJECT)Opt.xml -o $(PROJECT)Opt.vbin $(PROJECT)Opt.asm ../$(RESINC)
	@sed -n 's/^\(0x[0-9A-Fa-f]*\),[^,]*,[0-9]*,__function_dos_print_prompt_s0$$/\1,V32DOS.c,0,dos_print_prompt/p' obj/$(PROJECT)Opt.vbin.debug >> obj/$(PROJECT)Opt.vbin.debug
	@# v32as 20261029 and later (V32DBG markers): the function column of the .debug file is the C name with its _s0 suffix on every entry
	@sed -n 's/^\(0x[0-9A-Fa-f]*\),[^,]*,[0-9]*,dos_print_prompt_s0$$/\1,V32DOS.c,0,dos_print_prompt/p' obj/$(PROJECT)Opt.vbin.debug | head -1 >> obj/$(PROJECT)Opt.vbin.debug
	$(Q)sh tools/mkrom.sh obj/$(PROJECT)Opt.xml $@ $(RESINC)

# examples/bootsim.c: the BIOS's side of the boot sector (docs/BOOT.md), a
# cartridge to try against a card image:  V32SHOT_CARD=card.memc v32shot ...
bootsim: bin/bootsim.v32

bin/bootsim.v32: examples/bootsim.c
	@mkdir -p obj/bootsim bin
	$(call say,CC,examples/bootsim.c)
	$(Q)$(V32CC) $(CCFLAGS) $(ROMXML) --rom-xml obj/bootsim/bootsim.xml -o obj/bootsim/bootsim.asm examples/bootsim.c
	$(call say,AS,obj/bootsim/bootsim.asm)
	$(Q)$(V32AS) -o obj/bootsim/bootsim.vbin obj/bootsim/bootsim.asm
	$(Q)sh tools/mkrom.sh obj/bootsim/bootsim.xml $@

# The console build: v32cc -> v32as -> packrom. The debug files (-g) are the C-line map that
# v32sim reads (v32sim -L C --source --cart-c-debug=obj/V32DOS.vbin.debug bin/V32DOS.v32); v32as is
# run in obj/ so that the map's assembly file name (v32cc writes it without a directory) matches.
$(CART): $(SOURCES) $(RESINC)
	@mkdir -p obj bin
	@test -n "$(HAVEROMXML)" || { echo "$(V32AS) has no --rom-xml (v32as 20261109 or later is needed for the ROM definition)"; exit 1; }
	@# the modules first: mod/buildcc.sh also rewrites mod/ccfiles.h, which V32DOS.c includes (compiled before it, a fresh tree's
	@# cart served the project zip's CC.COM from C:\CC while the C: volume had the new one: 20261125b)
	@test -f obj/mod/SETUP.COM || $(SUBMAKE) obj/mod/SETUP.COM
	@test -f obj/mod/CC.COM || ! test -d $(V32CC_SRC)/src || { sh tools/say.sh MODS "CC.COM, V32AS.COM (for the C: volume)"; sh tools/modrun.sh sh mod/buildcc.sh; }
	$(call say,CC,$(PROJECT).c -> obj/$(PROJECT).asm)
	$(Q)$(V32CC) $(CCFLAGS) -g $(NOBS) -o obj/$(PROJECT).asm $(PROJECT).c
	@# C: for the kernel inside V32BIOS: a data volume at the very end of the program ROM (tools/mkcartvol.sh, src/fs.c dfs_mount_cartrom)
	$(Q)if [ -f obj/mod/CC.COM ] && [ -f obj/mod/SETUP.COM ] && command -v python3 >/dev/null; then \
	    sh tools/say.sh DATA "C: volume -> obj/cartvol.bin"; MODDIR=obj/mod sh tools/mkcartvol.sh obj/cartvol.bin && printf '\n; the data volume: C: for V32DOS inside V32BIOS\ndatafile "cartvol.bin"\n' >> obj/$(PROJECT).asm; \
	else echo "(no C: volume appended to the cartridge: make mods and make cc first, and python3 is needed)"; fi
	$(call say,AS,obj/$(PROJECT).asm)
	$(Q)cd obj && $(V32AS) -g --map $(PROJECT).asm.debug --rom-xml $(PROJECT).xml -o $(PROJECT).vbin $(PROJECT).asm ../$(RESINC)
	$(Q)sh tools/mkrom.sh obj/$(PROJECT).xml $(CART) $(RESINC)

# the toolchain: v32nix-style bootstrap archive -> toolchain/ (tools/bootstrap.sh); then
#   . tools/env.sh
bootstrap:
	@test -n "$(BOOT)" || { echo "usage: make bootstrap BOOT=/path/to/V32DOS-bootstrap-YYYYMMDD.tar.gz  [V32SIM_HOME=/path/to/v32sim, optional: instead of the bundled v32sim]"; exit 1; }
	sh tools/bootstrap.sh "$(BOOT)"

# host tools: every tools/*.c becomes bin/<name>
tools: $(TOOLS)

bin/%: tools/%.c
	@mkdir -p bin
	$(call say,HOSTCC,$@)
	$(Q)$(CC) $(CFLAGS) -o $@ $<

# install: the host tools (v32link, v32mem, v32mod, v32pack, v32rom) to ~/bin/bin.$(ARCH) or ~/bin, and the cartridge (and
# V32BIOS.v32 / the optimized ones, when built) to ~/share/V32DOS/.  sysinstall: the same under $(PREFIX) (default /usr/local;
# DESTDIR for packaging): bin/ and share/V32DOS/.  (bios-install puts V32BIOS where the Vircon32 emulator looks for it.)
PREFIX   ?= /usr/local
ARCH     ?= $(shell uname -m)
DATADIR   = $(PREFIX)/share/V32DOS
CARTS     = $(wildcard bin/V32DOS.v32 bin/V32DOSOpt.v32 bin/V32BIOS.v32 bin/V32BIOSOpt.v32)

install: all
	@if [ -d ~/bin/bin.$(ARCH) ]; then d=~/bin/bin.$(ARCH); elif [ -d ~/bin ]; then d=~/bin; else d=; \
	    echo "Skipping the tools: neither ~/bin/bin.$(ARCH) nor ~/bin exist"; fi; \
	for t in $(TOOLS); do [ -n "$$d" ] && { echo "Installing $$t to $$d/"; install -m 755 $$t $$d/; }; done; \
	mkdir -p ~/share/V32DOS; for c in $(CARTS); do echo "Installing $$c to ~/share/V32DOS/"; install -m 644 $$c ~/share/V32DOS/; done

uninstall:
	@for t in $(TOOLS); do rm -f ~/bin/bin.$(ARCH)/$$(basename $$t) ~/bin/$$(basename $$t); done; rm -rf ~/share/V32DOS

sysinstall: all
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(DATADIR)
	for t in $(TOOLS); do install -m 755 $$t $(DESTDIR)$(PREFIX)/bin/; done
	for c in $(CARTS); do install -m 644 $$c $(DESTDIR)$(DATADIR)/; done
	@echo "Installed the tools to $(PREFIX)/bin and the cartridge(s) to $(DATADIR)"

sysuninstall:
	@for t in $(TOOLS); do rm -f $(DESTDIR)$(PREFIX)/bin/$$(basename $$t); done; rm -rf $(DESTDIR)$(DATADIR)

# remove everything the build and the put target made; the generated
# Make.sh / Make.bat stay (they are hand-written)
clean:
	$(call say,CLEAN,bin obj put toolchain ...)
	$(Q)rm -rf bin obj put toolchain Make.sh Make.bat *.zip *.patch ../$(PROJECT)-project-*.zip

# a source archive: obj/, bin/, put/ and other zips stay out, and the
# entries are relative, so it unpacks directly into the project base
archive: clean bios-clean
	$(Q)rm -f ../$(ARCHIVE)
	$(call say,ZIP,../$(ARCHIVE))
	$(Q)zip -r ../$(ARCHIVE) . -x 'obj/*' 'bin/*' 'put/*' 'bios/obj/*' 'bios/bin/*' 'bios/put/*' '.git/*' '*.zip'
	@echo "../$(ARCHIVE) written"

# the context-library reload bundle: Makefile as text, every .md file
# (outside tools/, which is copied whole), and all of tools/
put:
	@mkdir -p          put
	@cp    -v V32DOS.c put/
	@cp    -v src/*.c  put/
	@cp    -v mod/*.c mod/*.h mod/build.sh put/
	@cp    -v Makefile put/Makefile.txt
	@cp    -v *.md     put/
	@cp    -v tools/*  put/
	@echo "put/ ready: Makefile.txt, every .md file, and all of tools/"

# Show the V32DOS version and stamp it everywhere it is written. The single source is
# `#define DOS_VERSION "..."` in V32DOS.c; the places that repeat it (the example in
# mod/dosapi.h's comment) are rewritten from it. `make version` prints it; `make version VERSION=20261123-dev` (also V=..., or
# V=today) sets the source first, and a version of the form YYYYMMDD[-status] also sets V32BIOS's BIOS_DATE (YYYY.MM.DD) and the
# date in its ID string. `make version BV=1.01` does the same for V32BIOS's BIOS_VERSION (bios/Makefile). Portable sed only.
NEWVERSION := $(if $(filter command line,$(origin VERSION)),$(VERSION),$(if $(filter-out 1,$(V)),$(V)))
version:
ifneq ($(strip $(NEWVERSION)),)
	@v="$(NEWVERSION)"; [ "$$v" = today ] && v=$$(date +%Y.%m.%d); \
	sed "s/^\(#define[[:space:]]*DOS_VERSION[[:space:]]*\)\"[^\"]*\"/\1\"$$v\"/" V32DOS.c > V32DOS.c.tmp && mv V32DOS.c.tmp V32DOS.c; \
	echo "V32DOS.c: DOS_VERSION is now $$v"
endif
	@v=$$(sed -n 's/^#define[[:space:]]*DOS_VERSION[[:space:]]*"\(.*\)".*/\1/p' V32DOS.c); \
	sed "s|\(char \*dos_version;[[:space:]]*/\* \)\"[^\"]*\"|\1\"$$v\"|" mod/dosapi.h > mod/dosapi.h.tmp && mv mod/dosapi.h.tmp mod/dosapi.h; \
	echo "V32DOS $$v (mod/dosapi.h stamped)"
	@v=$$(sed -n 's/^#define[[:space:]]*DOS_VERSION[[:space:]]*"\(.*\)".*/\1/p' V32DOS.c); \
	d=$$(echo "$$v" | sed -n 's/^\([0-9]\{4\}\)\.\{0,1\}\([0-9]\{2\}\)\.\{0,1\}\([0-9]\{2\}\)\(-.*\)\{0,1\}$$/\1.\2.\3/p'); \
	$(MAKE) --no-print-directory -C $(BIOS_DIR) version V=$(BV) $${d:+D=$$d}

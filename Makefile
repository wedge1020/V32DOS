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
# *    cart      the console build only (via Make.sh / Make.bat)
# *    tools     every tools/*.c, built into bin/ with the host compiler
# *    clean     remove bin/ obj/ put/ and any .zip files
# *    archive   a zip of the project; its paths are relative, so it
# *              extracts straight into the project base
# *    put       a put/ bundle for reloading the context library:
# *              Makefile as Makefile.txt, every .md file, all of tools/
# *
# *  The host compiler for tools is $(CC) (default: cc) with $(CFLAGS);
# *  override with e.g.  make CC=clang CFLAGS=-O2
# * ****************************************************************************

PROJECT    := v32dos
CART       := bin/$(PROJECT).v32

V32C       := v32c
# MATH_H: keeps v32c++'s bundled libc from defining its own abs() while the
# SDK's math.h is included -- without it sin/cos/tan/sqrt/atan2 come out
# undeclared. It is baked into Make.sh when v32c generates it from this
# command line, so it must be on the init call too.
V32C_FLAGS := -D MATH_H

CFLAGS     := -O2 -Wall -Wextra
ARCHIVE    := $(PROJECT)-project.zip

SOURCES := v32dos.c $(wildcard src/*.c)
TOOL_SRC := $(wildcard tools/*.c)
TOOLS    := $(TOOL_SRC:tools/%.c=bin/%)

.DEFAULT_GOAL := all
.PHONY: all cart tools clean archive put

all: cart tools

cart: $(CART)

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
archive:
	rm -f ../$(ARCHIVE)
	zip -r ../$(ARCHIVE) . -x 'obj/*' 'bin/*' 'put/*' '.git/*' '*.zip'
	@echo "../$(ARCHIVE) written"

# the context-library reload bundle: Makefile as text, every .md file
# (outside tools/, which is copied whole), and all of tools/
put:
	@mkdir -p          put
	@cp    -v v32dos.c put/
	@cp    -v src/*.c  put/
	@cp    -v Makefile put/Makefile.txt
	@cp    -v *.md     put/
	@cp    -v tools/*  put/
	@echo "put/ ready: Makefile.txt, every .md file, and all of tools/"

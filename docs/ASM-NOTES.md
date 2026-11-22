# ASM.COM and compiler output

ASM (mod/asm.c) assembles what v32cc writes for a V32DOS module, and writes the
same module file, byte for byte, as tools/v32mod.c does on a PC. The input is the
text `v32mod -w DIR -p ... mod/X.c` leaves in `DIR/A.asm` (what CC.COM hands
to ASM); the command is `ASM -p -o X.COM X.ASM` (`-d` for a driver, `-a N` for
another API version; the default stamp is DOSAPI_VERSION).

## Constructs added for compiler output

| construct | meaning (as v32as has it) |
|---|---|
| `.name` / `.name:` | a file-local label: after the global label `_f:`, `.name` is `_f__name`. A use before any global label is an error. |
| `label+N`, `label-N` | a label plus a constant, wherever a label is accepted (`[__data_base+3]`, `[_os+N]`, `pointer _t+2`). |
| `%ifdef` `%ifndef` `%else` `%endif` | conditional text on a `%define` (nesting up to 32). |
| `datasym NAME` | NAME is the base of the module's data (value 0). A word that refers to `NAME+N` gets a DATA relocation (kind D); every other label word is a CODE relocation (kind C), as `v32as -r` lists them. |
| `%define global___v32mod_end N` | the sentinel v32mod appends: data size = N + 1. Without it, the highest data word referred to + 1 (at least 1, for `_os`). |
| start section | a source without `_main` brings its own `call init / call main / hlt`; ASM then drops the one it would write. If the compiler wrote only `call __function_main / hlt`, ASM adds the empty initializer `__v32mod_noinit` at the end, as v32mod does. |

`global_os` must be 0 (dosmod.h declares `os` first), as v32mod checks.

## Limits and memory

`MOD_WORDS` follows `MOD_MAX_WORDS` (524288 words, mod/dosapi.h). ASM asks for
the image buffer and one relocation buffer (code relocations from the bottom,
data ones from the top) of that size, and halves both until they fit, down to
65536 words, so a console with less free memory still assembles every module
of the tree (the biggest, BASIC.COM, is about 36 000 words).

## Errors

Any failure (bad option, missing file, any error, out of memory, cannot write)
sets errorlevel 1 and writes no file; success sets errorlevel 0. (A write that
fails half way, a full disk, is not detected: fputc is not checked.)

## Not supported

The `-A` path of v32mod (assembly from v32cc with the hosted libc, data size from
the `.sym` file) is not ASM's input: there is no `.sym` reader. Boot images (`-b`
modules of v32mod, bootdemo.c) are not compared; ASM's `-b` is the BIOS VBIN.

## Test

`sh tests/asmdiff.sh` builds every -d and -p module of mod/build.sh and
tests/reloc.c with bin/v32mod, runs ASM on the PC (examples/asmhost.c, whose
exit status is the errorlevel), compares the files, and checks that bad sources
give errorlevel 1 and no output.

## ASM.COM, V32AS.COM and the host v32as (round 11)

**What `mod/asm.c` is.** ASM.COM is *not* v32as. It is a separate assembler of 2,463 lines of module-style C (no libc, `os` table only), with a
hand-written scanner and parser in place of v32as's flex and bison, written to run inside a 65,536-word module (now 524,288) and to make *modules*:
it knows which words of the image are addresses, so it writes the relocation lists, the data size, the API stamp and the checksum itself. Its output
is the same file `tools/v32mod.c` makes on a PC (v32cc, then v32as with `-r`, then packing): `tests/asmdiff.sh` compares 39 cases byte for byte. It is
24 K image words (ASM.COM is 108,892 bytes). It understands the instruction set, the data directives, `%define` and `%ifdef/%ifndef/%else/%endif`, the
compiler's `.local` labels, `label+N`, `datasym` and `__v32mod_end`, and writes `.COM`, `.SYS`, a cartridge VBIN (`-c`) or a BIOS VBIN (`-b`),
and `-l` lists labels. It does not have v32as's preprocessor (`%macro`, `%include`, `%rep`, `%if`, `%eval`), debug files (`-g`), `--symbols`, `-r`
relocation lists, objects (`-c` there means a *cartridge* VBIN), listings or `%title/%texture`. Its relation to v32as is "same language for what it
reads, byte-identical VBIN for the same code"; it shares no source.

**V32AS.COM is v32as.** Since round 11 the cartridge also carries the real thing: `C:\CC\V32AS.COM` (started by `C:\DOS\V32AS.BAT`, so `V32AS` works
from the path) is v32as's own sources (`toolchain/src/v32as/src/*.c` minus the linker `ld.c`, plus the flex/bison output in `gen/`), unmodified, compiled
by v32cc `--hosted` with `mod/vas.c` as the glue (the recipe of CC.COM: `mod/buildvas.sh`). Every option of the host tool works because the command line
is passed to v32as's own `main`: `-b -c -g -o -r --symbols --symbols-all --map -E -P -D -I -w --stats ...`, macros and all of the preprocessor,
`%title/%texture/%sound` with `--rom-xml`. `tests/vasdiff.sh` assembles eight cases on the console and compares every file written (VBIN, `-g` debug
files, `--symbols --symbols-all`, `-r`, a `-c` object, a macro file) with the host's: **8 of 8 identical**. `tests/session15.txt` has it in a typed session
(exit status, `--symbols-all`, `-r`, an error, the usage line).

| | ASM.COM | V32AS.COM |
|---|---|---|
| image | 24 K words | 142,200 words (6,724 data), 616,284 bytes as a file |
| limit 524,288 words | 5% | 27% (a module's image and data; the heap is separate) |
| heap (v32as `--stats`) | a fixed table set, in the module's data | 34,615 words used after preprocessing `dir`'s assembly (1,389 lines); about 25 words a line, so BASIC (19.7 K lines) is about 490 K words of the 1.9 M words V32DOS leaves free |
| assembling `DIR.ASM` (same module), frames from the prompt | 443 | 647 (`-g`: 696): about 200 frames more, nearly all the load of the 142 K-word image (3.4 s) |
| output | module (`.COM/.SYS`) with relocations | VBIN / object / listing / the files of the options |

**Why ASM.COM is not replaced.** The module pipeline needs what v32mod adds around v32as: the relocation-aware packing (`-A`: data size from the `.sym` file,
the `__v32mod_noinit` patch, the checksum, the API stamp). That packer is a host tool (`tools/v32mod.c`); porting it to the console would be a second
program the size of ASM's back end, to save the 24 K-word assembler and pay 142 K words and 3 s of load on every `CC`. CC.COM would also have to link
both v32cc and v32as in one module (310 K words) or exec two big modules in turn (the second load every time). So CC keeps `ASM -p`, which is smaller,
faster and tested byte for byte; V32AS is the tool for everything else (hand-written assembly with macros, objects, symbol and relocation files,
`-g`), at no cost to anyone who does not run it. What it cannot do: the interactive mode (no file named prints the usage), `%include` of v32as's `lib/*.inc`
(`control.inc`, `v32as.inc` are not on the cartridge: copy them next to the source), and the cart does not carry v32ld.

**What would be needed to unify them**: a console packer (v32mod's `-A`, about 250 lines once the host `system()` calls are gone) as a fourth mode of
V32AS.COM (`V32AS -p`), then CC could drop ASM.COM for a 142 K-word assembler, losing 3 s per compile. Not worth it until the loader reads a module
straight into its image (docs/CC.md, "Loading takes 2.9 s").

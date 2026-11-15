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

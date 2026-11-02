# v32cc / v32as vs. stock Vircon32 C and v32c++

> **Update 2026-11-02 (v32cc 20261102-dev):** V32DOS builds and passes its sessions with this compiler unchanged (`make full`; the only difference from the
> stored screens was the version line). The news in v32cc is in the C library, not in anything V32DOS uses: curses is split into windows over a back end
> (the `v32term` screen on the bare console, or escape sequences on a tty for programs hosted by v32nix, selected with `--hosted-libc=v32nix`), and the mode
> calls are functions. V32DOS does not use curses.
>
> **Update 2026-10-25:** v32cc 20261025-dev fixes or answers items 3, 4, 5, 6, 8 and 9 below (and 10 is unchanged); the list is kept as it was found. See `PROPOSAL-STATUS.md`.

V32DOS (the cart, its 28 modules, the BIOS's C and the embedded kernel) builds with `v32cc` + `v32as`. The differential sweep
over the 135 v32cxx test programs (stock vs v32cc vs v32cc `--null 0`) compiles and assembles all of them with v32cc/v32as.
What differs, in decreasing order of importance:

1. **NULL is -1 by default** (as in stock). v32c++-generated code and V32DOS assume 0, so every V32DOS build passes `--null 0`.
   Without it zero-initialised pointers are non-null (symptom: the cart halted at IP 0x20, a call through a null `layer_close`).
   This is the cause of nearly all sweep differences; it is a convention clash, not a bug.
2. **Signed `>>` is arithmetic natively.** v32c++ lowers signed shifts assuming a logical-shift target. Running v32c++ output
   through v32cc lowers twice. The BIOS needed `v32c++ --no-signed-shift` until it was ported to C (2026-10-25); now moot.
3. **`#sound NAME "file"` defines no id `NAME`** in v32cc (stock does). V32DOS adds `#define SND_TONE 0` under `__V32CC__`.
4. **`--rom-xml` names the unconverted .wav/.png.** Stock expects converted files; `tools/mkrom.sh` runs `wav2vircon` and
   `png2vircon` and rewrites the xml before `packrom`.
5. **Static functions used before their definition** without a prototype (accepted by stock) give "undefined reference" in v32cc
   (hit in `mod/spacesave.c`; fixed with prototypes).
6. **Dead globals are removed**, so symbols a tool depends on need `-k NAME` (v32mod keeps `__v32mod_end`).
7. **`v32as -g --map F.asm.debug`** must run in the directory of the asm, or the map is empty (the map stores the bare file name).
8. **No `-E`** (preprocess only) in v32cc.
9. **v32cc's hosted libc cannot replace `<v32libc.c>`** (v32term internals: palette/want/shown/dirty are not exposed). V32DOS
   still compiles v32cxx's libc as source.
10. Quoted includes resolve relative to the including file (stock does too, so `-I .` is needed for `src/*.c` including `mod/*.h`).

Not a gap but open: `(T*)0` stock-compatibility spelling, `v32opt` (Opt builds): works on the default v32cc output since the version that scopes `.local` labels per function (`make opt`, `make bios-opt`; sessions 1-5 pass on all four builds), the BIOS is C now (see `bios/`).

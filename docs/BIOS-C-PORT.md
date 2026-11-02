# V32BIOS: the port from C++ to C (2026-10-25)

V32BIOS was C++ only in one respect: eight `class`es with methods (`Bios`, `Input`, `Sound`, `Settings`, `Hardware`, `Clock`,
`MemTest`, `Text`). No templates, overloads, references, operators or inheritance. It is plain C now and builds with
`v32cc -b` + `v32as -b`; v32c++ is no longer used anywhere in the build.

## The mapping
| C++ | C |
|---|---|
| `class Bios { int warm; void post (void); };` | `typedef struct Bios { int warm; } Bios;` and `int bios_post (Bios *self);` |
| `int Bios::post (void) { ... warm ... }` | `int bios_post (Bios *self) { ... self->warm ... }` |
| `bios.post ()` / `b->settings.get (S_X)` | `bios_post (&bios)` / `settings_get (&b->settings, S_X)` |
| `this` | `self` |
| `private:` / `public:` | dropped (everything is public) |
| `.hpp` / `.cpp` | `.h` / `.c` |

The function prefix is the class name in lower case. The translation was done by a throw-away script (`attic/cxx2c.py`), then
the headers were tidied by hand. Struct layouts, RAM use and the order of everything else are unchanged.

## Build
`v32cc -b --null 0 -g -I . --rom-xml obj/V32BIOS.xml -o obj/V32BIOS.asm V32BIOS.c`, `v32as -b -g --map`, `png2vircon`, `wav2vircon`,
then the ROM definition's file names are pointed at the converted textures/sounds with `sed` and `packrom` packs it (`make`, `Make.sh`;
`Make.bat` does the same with PowerShell and is untested). `-I .` is needed because the sources include `inc/...` relative to the project.

## Verified
* 21 screenshots (boot, F8 menu, SETUP walk-through at 7 frames each, `bios/tests/shots.sh`): 20 pixel-identical to the C++ build; the 21st
  is the snake cartridge's randomly placed food, which depends on timing.
* `divz` (error screen) and `frames` (RAM zero at hand-over) carts: identical.
* The DOS regression session (`tests/run.sh bin/V32DOS.v32 bin/V32BIOS.v32`) gives byte-identical output with the C and the C++ BIOS.
* The BIOS is about 1,300 words smaller (151,519 vs 152,853 words before the kernel is linked in).

The old sources: `attic/v32bios-cxx-sources.tar.gz`.

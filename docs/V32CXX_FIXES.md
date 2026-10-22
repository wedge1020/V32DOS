# v32c++ issues seen building V32DOS / V32BIOS (2026-10-22)

Built with the transpiler from `v32cxx-project.zip` (the 12:05 upload), real Vircon32 toolchain (`compile` v26.04.24).
The two earlier limitations are fixed and in use (`#include` inside an `asm { }` body: `bios/src/romvol.cpp`; `malloc_block *` member
access: `src/loader.c`'s heap walk); behaviour is unchanged (MEM output identical, SETUP and batch tests re-run). What is left, most useful first.

A clean `make full` (DOS cart, 24 modules, BIOS) now prints exactly **four** warnings: items 3, 4 and 5 below (`environ`, `INT_MIN`, and `this` twice). Note that the
Vircon32 `compile` stops after 10 warnings ("maximum warnings have been reached"), so fixing some reveals others: three were hidden
behind that cap and are fixed in the project's own code (patch 9).

## 1. A declaration of an unknown type is silently parsed as an expression

When v32c++ does not know a type, `T *b;` is read as the multiplication `T * b` and printed as a parenthesized expression statement.
No diagnostic; the Vircon32 compiler then fails at the next line with a message that points nowhere useful.

```c
/* a.c  --  build WITHOUT the SDK headers findable (no include/ beside `compile` on PATH, no $V32CXX_SDK_INCLUDE) */
#include "misc.h"
int f(void)
{
    malloc_block *b;                    /* generated:   (malloc_block * b);   */
    int s = 0;
    for (b = malloc_first_block; (int)b != -1 && (int)b != 0; b = b->next)
        if (b->free) s += b->size;
    return s;
}
int main(void) { return f(); }
```
Real case: `obj/v32dos.c:17895:21: fatal error: expected ')'` for `(malloc_block * b);` in `api_heap_info`, after `v32c++` printed nothing.
With the SDK headers found it works (the fix). Expected: a warning when an expression statement has no side effect (`T * b;`, and
in general `a * b;`), naming the likely cause: "`malloc_block * b;` has no effect: `malloc_block` is not a known type (SDK headers
not found? see $V32CXX_SDK_INCLUDE)". Better still, in C mode and for `Ident * Ident ;` where the first name is not a declared variable,
treat it as a declaration of a pointer to an opaque type.

## 2. SDK include directory is looked up in $PATH entries as written (symlinks not followed)

`build_sdk_include_dirs` (`src/main.c`) probes `<dir on PATH>/include/video.h` beside an executable `compile`. When `compile` is a symlink
into the SDK build (`~/bin/compile -> ~/sdk/bin/compile`) the include directory beside the *link* does not exist, nothing is found,
and item 1 follows. Suggest also probing beside `realpath(compile)`. Low priority (a normal install has `include/` beside `compile`);
it cost a rebuild to find here. A one-line note in the "SDK headers not found" case would also help: v32c++ is silent when no SDK
include directory was found at all.

## 3. `variable "environ" is not used`, in every program that includes the libc

`libc/v32libc.c:560`: `char **environ = NULL;` (declared `extern char **environ;` "always empty" in `v32libc.h:211`). The Vircon32 compiler
warns about the unused global in every build, in programs that never touch it:

```
obj/v32dos.c:1141:18: warning: variable "environ" is not used
```
Suggest: emit it only when the program references it (as with other libc parts), or give it a use (`environ;` in the generated
prologue), or drop the definition.

## 4. `'INT_MIN' redefined` between the SDK's `math.h` and the libc

```
/…/cxx2/libc/v32libc.h:58: warning: 'INT_MIN' redefined (previous definition at <SDK>/include/math.h:28)
```
Reproduce: `#include "math.h"` (a pass-through that v32c++ now also *reads*) then `#include <v32libc.c>`. The two definitions differ in text:
SDK `#define INT_MIN 0x80000000`, libc `#define INT_MIN (-2147483647 - 1)` (`INT_MAX` is identical, so it does not warn). New with this
transpiler (v32dos.c includes `math.h` first, as its comment explains). Suggest `#ifndef INT_MIN` / `#undef INT_MIN` in `v32libc.h`
(same for `LONG_MIN`, which is defined from it), or make the preprocessor skip the warning when a header read for macros is the
earlier definition.

## 5. Unused parameters and `this`: the compiler warns, the transpiler cannot be told to be quiet

The Vircon32 compiler warns `argument "x" is not used`. Two kinds, both legitimate source:

* **`this`** of a method that touches no member. V32BIOS: `Sound::play_cell` (uses only free functions), and the empty
  `Bios::hardware_error_screen`:
  ```
  obj/V32BIOS.c:1241:48: warning: argument "this" is not used
  obj/V32BIOS.c:2429:40: warning: argument "this" is not used
  ```
* **A parameter required by a function-pointer type** (V32DOS's built-in commands are `void (*)(char *tail)`; seven stubs ignore `tail`).

`(void)tail;` in the source silences it (v32c++ prints `tail;`, which the compiler counts as a use; checked), and the project now does
that. For `this` there is no source-level way. Suggest: for a method (or function) whose parameter is never used, emit `this;` /
`name;` as the first statement under `--target vircon32` (or behind an option), or, for non-virtual methods that never use `this`, omit
the hidden parameter (which also saves a push per call; call sites change accordingly). Two of the four warnings are `this`.

## 6. (FIXED upstream 2026-10-22; workaround removed in patch 18) A ternary whose branches are pointers (or arrays) gets a wrongly typed temporary

Found writing `REN` wildcards (mod/ren.c). A `?:` whose result is a pointer, used as a function argument, is lowered through a
temporary `__v32_tern_tmpN` that is declared with the wrong type, and the Vircon32 compiler rejects the output.

```c
static void use(char *p, int n) { (void)p; (void)n; }
void main(void)
{
    char a[8];
    char b[8];
    int i = 1;

    use(i < 0 ? a + 1 : b, i);
}
```
`v32c --no-build-scripts tern.c` writes `char [8] __v32_tern_tmp0;` (the array type of `a`) and then `__v32_tern_tmp0 = (&a[0]) + 1;`:
```
tern_v.c:23:28: error: cannot assign a value to an array
tern_v.c:27:28: error: cannot assign a value to an array
```
With pointer-typed operands (`old + ol` / `old + od + 1`, both `char *`) the same lowering declared the temporary as `int`
(`error: cannot assign int* to const-qualified int` and `... int to const-qualified int*`). Expected: the temporary has the type of the
result after array-to-pointer decay (`char *`). The README says the ternary works anywhere, so this reads as a bug in the type
picked for the temp (first operand's declared type for arrays, `int` for pointer arithmetic).
Worked around in the source (an `if`/`else` assigning a `char *`), in `ren_merge` in both mod/ren.c and src/cmds.c.

## 7. A function-pointer PARAMETER inside a function-pointer struct member does not parse

Found moving BASIC to a module (`set_pump`, patch 19): a member of the API table that takes a callback.

```c
struct api { void (*set_pump)(void (*fn)(void)); };
```
`v32c` stops with a parse error at the inner `(*fn)`. Written with a typedef (`typedef void (*dos_hook)(void);` and
`void (*set_pump)(dos_hook fn);`) it works; that is what `mod/dosapi.h` does now. Expected: the declarator grammar is
the same inside a member as it is at file scope.

## 8. A literal `0` cannot be assigned or passed as a null function pointer

```c
typedef void (*hook)(void);
void set(hook h);
void f(void) { set(0); }        /* error: cannot assign int to void()* */
```
(`set(NULL)` is the same.) The workaround is a zero-initialised `static hook no_hook;` passed instead
(`mod/basic.c`: `no_pump`). C allows a null pointer constant here; the converter to the Vircon32 compiler probably
keeps the int type of the literal.

The same happens for a **data pointer** (`mod/v32dev.c` passes a `static int *no_data` instead of `0` when a request has no
payload), and a **function-pointer parameter inside a function-pointer member** does not parse at all
(`int (*f)(void (*h)(void))`; V32DOS uses a typedef, `dos_hook`).

## 9. A string literal that contains a control code gets a hidden global array, placed before the user's globals

`"\b \b"` (and other literals with a control character) become `__v32_strN` arrays in the data segment, ahead of the
program's own globals. Anything that relies on the order of the first globals breaks silently. V32DOS modules need
`os` to be data word 0 (the loader stores the API table pointer there before `main`); BASIC halted on its first
statement because a rub-out string had moved `os` to word 4. Worked around by calling `putc` for each character, and
`tools/v32mod.c` now checks that `os` is word 0 and refuses the module. Suggest: hidden string data after the user's
globals (or in the code stream like the other literals), or document the order.

## 10. `\x` escapes in a string literal are cut to 8 bits

`"\x1234"` is read as `\x34` (found porting the BASIC keyword table; worked around with `\0` octal and separate
characters). C says an out-of-range hex escape is an error; silently truncating it hides the typo.

## Notes (not bugs)

* **Vircon32 assembler:** `integer -2147483648` does not lex (the magnitude is out of range before the sign is applied);
  `0x80000000` does. `tools/v32rom.c` prints that one word in hex (it appears in a byte-addressed ROM volume).
* `v32c++` has `--silence-unused-args` now; V32DOS's own warnings (items 3, 4, 5) are unchanged, and the BIOS build still
  prints the two `this` warnings (the script does not pass the option).
* `compile` v26.04.24 ends a build after 10 warnings; `v32opt` is not installed here ("skipping the optimized build").
* Per-module logs (`obj/mod/*.work/*.log`) show `variable "__v32mod_end" is not used` / `__v32mod_pad`: markers V32DOS's own
  `tools/v32mod.c` adds on purpose; not a v32c++ matter.

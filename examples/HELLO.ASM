; HELLO.ASM -- a V32DOS program written in assembly.
;
;   ASM HELLO.ASM          makes HELLO.COM  (ASM -o NAME.COM to choose the name)
;   HELLO
;
; The system is reached through the API table: the word _os holds its address,
; and a member lies os_<name> words into the table. A call puts its arguments at
; [SP], [SP+1]... (reserve them with isub SP, n) and the result comes back in R0.
; Registers other than SP and BP are NOT preserved by a call, so a value that
; has to survive one lives in memory (_count below). os_puts(string) writes a
; string, os_putd(n) a number, os_putc(c) a character.

_main:
    isub SP, 1              ; room for one argument
    mov  R2, _greeting
    mov  [SP], R2           ; os->puts(greeting)
    mov  R1, [_os]
    iadd R1, os_puts
    mov  R1, [R1]
    call R1
_loop:
    mov  R2, [_count]       ; os->putd(count)
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putd
    mov  R1, [R1]
    call R1
    mov  R2, ' '            ; os->putc(' ')
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putc
    mov  R1, [R1]
    call R1
    mov  R2, [_count]       ; count = count - 1, again while it is above 0
    isub R2, 1
    mov  [_count], R2
    igt  R2, 0
    jt   R2, _loop
    mov  R2, '\n'           ; os->putc('\n')
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putc
    mov  R1, [R1]
    call R1
    iadd SP, 1
    ret

_count:
    integer 5
_greeting:
    string "Hello from assembly! Counting down: "

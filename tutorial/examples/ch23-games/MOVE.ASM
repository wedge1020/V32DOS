; MOVE.ASM -- a box the gamepad moves (the same program as MOVE.C and MOVE.BAS)
;   ASM MOVE.ASM        then  MOVE
; D-pad (or the arrows / WASD) moves, A (Space) beeps, Y (Esc) goes back to DOS.
;
; Every system call is the same four lines: the table's address from _os, plus the member's
; offset (os_pad, os_gfx_rect ... the assembler knows them), load the function, call it. The
; arguments go at [SP], [SP+1] ... and the result comes back in R0. Five words of arguments are
; reserved once, at the start, for the whole program. A call keeps only SP and BP: everything
; that must last lives in a labelled word (_bx, _by, _beeps ...).

_main:
    isub SP, 5                  ; room for up to five arguments
    mov  R1, [_os]              ; os->gfx_begin()
    iadd R1, os_gfx_begin
    mov  R1, [R1]
    call R1

_frame:
    ; ---- update: read the pad, move, beep -----------------------------------------------
    mov  R2, 0                  ; p = os->pad(0)
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_pad
    mov  R1, [R1]
    call R1
    mov  [_p], R0
    ilt  R0, 0                  ; nothing on port 0: no move
    jt   R0, _moved

    mov  R2, [_p]               ; left: bit DOS_PAD_LEFT (0), value 1
    and  R2, 1
    jf   R2, _noleft
    mov  R3, [_bx]
    isub R3, 4
    mov  [_bx], R3
_noleft:
    mov  R2, [_p]               ; right: bit 1, value 2
    and  R2, 2
    jf   R2, _noright
    mov  R3, [_bx]
    iadd R3, 4
    mov  [_bx], R3
_noright:
    mov  R2, [_p]               ; up: bit 2, value 4
    and  R2, 4
    jf   R2, _noup
    mov  R3, [_by]
    isub R3, 4
    mov  [_by], R3
_noup:
    mov  R2, [_p]               ; down: bit 3, value 8
    and  R2, 8
    jf   R2, _nodown
    mov  R3, [_by]
    iadd R3, 4
    mov  [_by], R3
_nodown:
    ; keep the box on the screen: 0 <= bx <= 608, 40 <= by <= 328
    mov  R2, [_bx]
    mov  R3, R2
    ilt  R3, 0
    jf   R3, _bxlow
    mov  R2, 0
_bxlow:
    mov  R3, R2
    igt  R3, 608
    jf   R3, _bxhigh
    mov  R2, 608
_bxhigh:
    mov  [_bx], R2
    mov  R2, [_by]
    mov  R3, R2
    ilt  R3, 40
    jf   R3, _bylow
    mov  R2, 40
_bylow:
    mov  R3, R2
    igt  R3, 328
    jf   R3, _byhigh
    mov  R2, 328
_byhigh:
    mov  [_by], R2

    mov  R2, 0                  ; os->pad_frames(0, DOS_PAD_A) == 1: A was just pressed
    mov  [SP], R2
    mov  R2, DOS_PAD_A
    mov  [SP+1], R2
    mov  R1, [_os]
    iadd R1, os_pad_frames
    mov  R1, [R1]
    call R1
    ieq  R0, 1
    jf   R0, _moved
    mov  R2, 0                  ; os->sound(0, 880, 6)
    mov  [SP], R2
    mov  R2, 880
    mov  [SP+1], R2
    mov  R2, 6
    mov  [SP+2], R2
    mov  R1, [_os]
    iadd R1, os_sound
    mov  R1, [R1]
    call R1
    mov  R2, [_beeps]
    iadd R2, 1
    mov  [_beeps], R2
_moved:

    ; ---- the way out: Y just pressed, or Ctrl-C ------------------------------------------
    mov  R2, 0
    mov  [SP], R2
    mov  R2, DOS_PAD_Y
    mov  [SP+1], R2
    mov  R1, [_os]
    iadd R1, os_pad_frames
    mov  R1, [R1]
    call R1
    ieq  R0, 1
    jt   R0, _done
    mov  R1, [_os]
    iadd R1, os_breakhit
    mov  R1, [R1]
    call R1
    jt   R0, _done

    ; ---- draw: everything, every frame ------------------------------------------------
    mov  R2, 1                  ; os->gfx_clear(1): blue
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_gfx_clear
    mov  R1, [R1]
    call R1
    mov  R2, 0                  ; os->gfx_rect(0, 0, 640, 32, 0): the black bar at the top
    mov  [SP], R2
    mov  [SP+1], R2
    mov  R2, DOS_SCREEN_W
    mov  [SP+2], R2
    mov  R2, 32
    mov  [SP+3], R2
    mov  R2, 0
    mov  [SP+4], R2
    mov  R1, [_os]
    iadd R1, os_gfx_rect
    mov  R1, [R1]
    call R1
    mov  R2, 8                  ; os->gfx_text(8, 6, "BEEPS", 15, 1)
    mov  [SP], R2
    mov  R2, 6
    mov  [SP+1], R2
    mov  R2, _beepstext
    mov  [SP+2], R2
    mov  R2, 15
    mov  [SP+3], R2
    mov  R2, 1
    mov  [SP+4], R2
    mov  R1, [_os]
    iadd R1, os_gfx_text
    mov  R1, [R1]
    call R1
    mov  R0, [_beeps]           ; the number after it: _itoa makes the text
    call _itoa
    mov  R2, 68                 ; os->gfx_text(68, 6, digits, 15, 1)
    mov  [SP], R2
    mov  R2, 6
    mov  [SP+1], R2
    mov  [SP+2], R0
    mov  R2, 15
    mov  [SP+3], R2
    mov  R2, 1
    mov  [SP+4], R2
    mov  R1, [_os]
    iadd R1, os_gfx_text
    mov  R1, [R1]
    call R1
    mov  R2, 400                ; os->gfx_text(400, 6, "Y: BACK TO DOS", 7, 1)
    mov  [SP], R2
    mov  R2, 6
    mov  [SP+1], R2
    mov  R2, _quittext
    mov  [SP+2], R2
    mov  R2, 7
    mov  [SP+3], R2
    mov  R2, 1
    mov  [SP+4], R2
    mov  R1, [_os]
    iadd R1, os_gfx_text
    mov  R1, [R1]
    call R1
    mov  R2, [_bx]              ; os->gfx_rect(bx, by, 32, 32, colour)
    mov  [SP], R2
    mov  R2, [_by]
    mov  [SP+1], R2
    mov  R2, 32
    mov  [SP+2], R2
    mov  [SP+3], R2
    mov  R2, 0xFF00C8FF         ; DOS_RGB(255, 200, 0): 0xFF, then blue, green, red
    mov  [SP+4], R2
    mov  R1, [_os]
    iadd R1, os_gfx_rect
    mov  R1, [R1]
    call R1

    mov  R1, [_os]              ; os->frame(): show it, wait for the next frame
    iadd R1, os_frame
    mov  R1, [R1]
    call R1
    jmp  _frame

_done:
    mov  R1, [_os]              ; os->gfx_end(): the text screen comes back
    iadd R1, os_gfx_end
    mov  R1, [R1]
    call R1
    mov  R2, _bye               ; "The box stopped after N beeps."
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_puts
    mov  R1, [R1]
    call R1
    mov  R2, [_beeps]
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_putd
    mov  R1, [R1]
    call R1
    mov  R2, _bye2
    mov  [SP], R2
    mov  R1, [_os]
    iadd R1, os_puts
    mov  R1, [R1]
    call R1
    iadd SP, 5
    ret

; _itoa: R0 (0 or more) as decimal text; returns its address in R0. Uses R1, R2.
; The digits are written backwards from the end of _digits: the last digit first.
_itoa:
    mov  R1, _digits
    iadd R1, 11                 ; the terminating 0 is already there
_itoa_next:
    isub R1, 1
    mov  R2, R0
    imod R2, 10
    iadd R2, '0'
    mov  [R1], R2
    idiv R0, 10
    mov  R2, R0
    igt  R2, 0
    jt   R2, _itoa_next
    mov  R0, R1
    ret

_bx:
    integer 304
_by:
    integer 164
_p:
    integer 0
_beeps:
    integer 0
_digits:
    integer 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
_beepstext:
    string "BEEPS"
_quittext:
    string "Y: BACK TO DOS"
_bye:
    string "The box stopped after "
_bye2:
    string " beeps.\n"

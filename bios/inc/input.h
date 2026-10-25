#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// input.h - keys: a v32io keyboard and/or the gamepads, as one stream of keys
//
// poll() looks at the devices ONCE PER FRAME (a v32kbd shows one key event per frame and
// loses it on the next: a frame without a poll can lose a key) and queues keys; get()
// takes them out. What comes out is
//
//   - the key codes of KEY_* in defines.h (arrows, Enter, Escape, F1-F12, Delete...)
//   - ordinary characters as they are ('a', '5', ...)
//   - KEY_SETUP      CTRL+S (DEL arrives as KEY_DELETE and F8 as KEY_F8)
//   - KEY_BOOTMENU   CTRL+B
//   - KEY_PLUS / KEY_MINUS   '+' or '=', '-', or the gamepad's R / L
//   - KEY_PAD_*      gamepad buttons (START, A, B, X, Y)
//
// POST turns them into "enter SETUP" (KEY_DELETE, KEY_SETUP, KEY_PAD_START) and "boot
// menu" (KEY_F8, KEY_BOOTMENU, KEY_PAD_Y); menus turn them into Enter and Escape with
// menu_key().
//
// Arrow keys, KEY_PLUS and KEY_MINUS repeat while held: after REPEAT_DELAY frames, then
// at the rate SETUP says. The v32io keyboard is read on its own port, and every OTHER
// gamepad port is read as a gamepad.
//
// A button that is already down when the BIOS starts does nothing until it is let go.
//
////////////////////////////////////////////////////////////////////////////////////////

#define  KEY_QUEUE               16

typedef struct Input
{
        // configuration (from SETUP)
        int   kbd_on;               // read the keyboard
        int   kbd_port;             // its gamepad port
        int   pad_on;               // read the gamepads
        int   repeat_rate;          // frames between repeats

        // keyboard decoding
        int   kbd_present;          // a gamepad is connected on the keyboard port
        int   kbd_strobe;           // strobe side of the latest event seen
        int   kbd_page;             // codepage prefix waiting for its payload
        int   kbd_page_frame;       // frame it arrived in
        int   ctrl;                 // number of Ctrl keys held (0-2)
        int   last_code;            // the latest key event: code ...
        int   last_pressed;         // ... and whether it was a press
        int   last_raw;             // the keyboard's 11 controls at the latest sample
        int   events;               // events seen so far

        // gamepad decoding
        int   pad_held;             // bit n = control n of an ordinary gamepad

        // the queue and the key that is repeating
        int   queue[KEY_QUEUE];
        int   head;
        int   tail;
        int   repeating;            // key that repeats (0: none)
        int   repeat_age;           // frames it has been held
        int   repeat_due;           // age at which it next repeats
        int   frame;                // frame of the latest poll (-1: none yet)
}
Input;

void input_init (Input *self, Settings *settings);
void input_configure (Input *self, Settings *settings);
void input_poll (Input *self);
int input_get (Input *self);  // next key, KEY_NONE when empty
void input_flush (Input *self);
void input_push (Input *self, int key);
void input_key_event (Input *self, int code, int pressed);
void input_read_kbd (Input *self, int now);
void input_read_pads (Input *self);
void input_start_repeat (Input *self, int key);
void input_stop_repeat (Input *self, int key);


// maps the keys a menu does not tell apart: the gamepad's START and A are Enter, B and X
// are Escape; everything else comes through as it is
int  menu_key (int key);

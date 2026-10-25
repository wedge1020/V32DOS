////////////////////////////////////////////////////////////////////////////////////////
//
// input.c - keys from a v32io keyboard and gamepads. See input.h.
//
////////////////////////////////////////////////////////////////////////////////////////

// the controls of the gamepad selected now, packed one bit each in the order of the
// console's ports: Left, Right, Up, Down, Start, A, B, X, Y, L, R
static int read_controls (void)
{
    int  raw     = 0;

    if (gamepad_left         () > 0) { raw = raw | 0x001; }
    if (gamepad_right        () > 0) { raw = raw | 0x002; }
    if (gamepad_up           () > 0) { raw = raw | 0x004; }
    if (gamepad_down         () > 0) { raw = raw | 0x008; }
    if (gamepad_button_start () > 0) { raw = raw | 0x010; }
    if (gamepad_button_a     () > 0) { raw = raw | 0x020; }
    if (gamepad_button_b     () > 0) { raw = raw | 0x040; }
    if (gamepad_button_x     () > 0) { raw = raw | 0x080; }
    if (gamepad_button_y     () > 0) { raw = raw | 0x100; }
    if (gamepad_button_l     () > 0) { raw = raw | 0x200; }
    if (gamepad_button_r     () > 0) { raw = raw | 0x400; }

    return raw;
}

int menu_key (int key)
{
    if ((key == KEY_PAD_START) || (key == KEY_PAD_A))
    {
        return KEY_ENTER;
    }
    if ((key == KEY_PAD_B) || (key == KEY_PAD_X) || (key == KEY_BACKSPACE))
    {
        return KEY_ESCAPE;
    }
    return key;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// init(): start with nothing held and nothing queued. Whatever the devices show right
// now has already happened: the keyboard device keeps its last event across a console
// reset, so the strobe side it shows is taken as the starting point (the old event
// must not be read as a new one), and gamepad buttons that are down count as held.
//
void input_init (Input *self, Settings *settings)
{
    int  port      = 0;
    int  state     = 0;

    self->head           = 0;
    self->tail           = 0;
    self->repeating      = 0;
    self->repeat_age     = 0;
    self->repeat_due     = 0;
    self->frame          = -1;
    self->kbd_present    = FALSE;
    self->kbd_strobe     = 0;
    self->kbd_page       = 0;
    self->kbd_page_frame = 0;
    self->ctrl           = 0;
    self->last_code      = 0;
    self->last_pressed   = 0;
    self->last_raw       = 0;
    self->events         = 0;
    self->pad_held       = 0;

    input_configure (self, settings);

    if (self->kbd_on)
    {
        select_gamepad (self->kbd_port);
        if (gamepad_is_connected ())
        {
            self->kbd_present = TRUE;
            self->kbd_strobe  = read_controls () & KBD_STROBE;
        }
    }

    for (port      = 0;
         port     <  4;
         port      = port + 1)
    {
        if ((self->kbd_on == FALSE) || (port != self->kbd_port))
        {
            select_gamepad (port);
            if (gamepad_is_connected ())
            {
                state = state | read_controls ();
            }
        }
    }
    self->pad_held       = state;

    select_gamepad (0);
}

void input_configure (Input *self, Settings *settings)
{
    self->kbd_on         = settings_get (settings, S_KBD);
    self->kbd_port       = settings_get (settings, S_KBDPORT);
    self->pad_on         = settings_get (settings, S_PADNAV);
    self->repeat_rate    = repeat_frames (settings_get (settings, S_REPEAT));
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the queue (a ring; when it is full the newest key is dropped)
//
void input_push (Input *self, int key)
{
    int  next      = (self->tail + 1) % KEY_QUEUE;

    if (next      != self->head)
    {
        self->queue[self->tail] = key;
        self->tail        = next;
    }
}

int input_get (Input *self)
{
    int  key       = KEY_NONE;

    if (self->head      != self->tail)
    {
        key         = self->queue[self->head];
        self->head        = (self->head + 1) % KEY_QUEUE;
    }
    return key;
}

void input_flush (Input *self)
{
    self->head           = 0;
    self->tail           = 0;
    self->repeating      = 0;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// repeat: one key at a time (the last one pressed), as on a PC
//
static int repeats (int key)
{
    return ((key >= KEY_UP) && (key <= KEY_RIGHT)) ||
           (key == KEY_PLUS) || (key == KEY_MINUS);
}

void input_start_repeat (Input *self, int key)
{
    if (repeats (key))
    {
        self->repeating  = key;
        self->repeat_age = 0;
        self->repeat_due = REPEAT_DELAY;
    }
}

void input_stop_repeat (Input *self, int key)
{
    if (self->repeating == key)
    {
        self->repeating  = 0;
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// key_event(): one keyboard event, as the key code (the key, not the character it types)
//
// The modifier keys are not keys here: Ctrl is only counted. Ctrl+S and Ctrl+B are the
// shortcuts for SETUP and the boot menu; other Ctrl combinations do nothing.
//
void input_key_event (Input *self, int code, int pressed)
{
    int  key       = code;

    self->last_code      = code;
    self->last_pressed   = pressed;
    self->events         = self->events + 1;

    if ((code == KEY_LCTRL) || (code == KEY_RCTRL))
    {
        if (pressed)
        {
            self->ctrl   = self->ctrl + 1;
        }
        else if (self->ctrl > 0)
        {
            self->ctrl   = self->ctrl - 1;
        }
        return;
    }

    if ((code == KEY_LSHIFT) || (code == KEY_RSHIFT) || (code == KEY_CAPSLOCK) ||
        (code == KEY_LALT)   || (code == KEY_RALT)   ||
        (code == KEY_LGUI)   || (code == KEY_RGUI))
    {
        return;
    }

    if ((code == '=') || (code == '+'))
    {
        key        = KEY_PLUS;
    }
    else if (code  == '-')
    {
        key        = KEY_MINUS;
    }

    if (pressed    == FALSE)
    {
        input_stop_repeat (self, key);
        return;
    }

    if (self->ctrl       >  0)
    {
        if (code   == 's')
        {
            input_push (self, KEY_SETUP);
        }
        else if (code == 'b')
        {
            input_push (self, KEY_BOOTMENU);
        }
        return;
    }

    input_push (self, key);
    input_start_repeat (self, key);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// read_kbd(): follow the keyboard on its gamepad port.
//
// The v32kbd shows its latest key event as packed gamepad controls: the strobe (Left or
// Right) alternates for every new event, Up says press (else release), and the key
// code sits in the controls from Start up. Characters that are not on a US keyboard
// arrive as a codepage prefix and then a payload event, which must not be mistaken for
// keys (this BIOS has no use for them, so both are dropped).
//
void input_read_kbd (Input *self, int now)
{
    int  raw       = 0;
    int  side      = 0;
    int  code      = 0;

    select_gamepad (self->kbd_port);

    if (!gamepad_is_connected ())
    {
        self->kbd_present = FALSE;
        self->kbd_page    = 0;
        self->ctrl        = 0;
        self->repeating   = 0;
        return;
    }

    // just plugged in: its history starts over, and it shows every control released
    // whatever the device really holds
    if (self->kbd_present == FALSE)
    {
        self->kbd_present = TRUE;
        self->kbd_strobe  = 0;
        self->kbd_page    = 0;
    }

    raw            = read_controls ();
    self->last_raw       = raw;
    side           = raw & KBD_STROBE;

    if ((side     == 0) ||
        (side     == self->kbd_strobe))
    {
        return;
    }

    self->kbd_strobe     = side;
    code           = (raw >> KBD_CODE_SHIFT) & KBD_CODE_MASK;

    // a prefix is waiting: this event is its payload, whatever its code (one that waited
    // too long was lost with its payload: forget it)
    if (self->kbd_page  != 0)
    {
        if ((now - self->kbd_page_frame) <= KBD_PAGE_TIMEOUT)
        {
            self->kbd_page = 0;
            return;
        }
        self->kbd_page    = 0;
    }

    if ((code     == KEY_PAGE_HIGH) ||
        (code     == KEY_PAGE_LOW))
    {
        self->kbd_page       = code;
        self->kbd_page_frame = now;
    }
    else if (code  >  0)
    {
        input_key_event (self, code, (raw & KBD_PRESSED) != 0);
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// read_pads(): every gamepad port but the keyboard's, together, as one gamepad. A button
// that goes down becomes a key.
//
void input_read_pads (Input *self)
{
    int  port      = 0;
    int  state     = 0;
    int  edge      = 0;
    int  released  = 0;

    for (port      = 0;
         port     <  4;
         port      = port + 1)
    {
        if ((self->kbd_on == FALSE) || (port != self->kbd_port))
        {
            select_gamepad (port);
            if (gamepad_is_connected ())
            {
                state = state | read_controls ();
            }
        }
    }

    edge           = state & (~self->pad_held);
    released       = self->pad_held & (~state);
    self->pad_held       = state;

    if (edge & 0x001) { input_push (self, KEY_LEFT);  input_start_repeat (self, KEY_LEFT);  }
    if (edge & 0x002) { input_push (self, KEY_RIGHT); input_start_repeat (self, KEY_RIGHT); }
    if (edge & 0x004) { input_push (self, KEY_UP);    input_start_repeat (self, KEY_UP);    }
    if (edge & 0x008) { input_push (self, KEY_DOWN);  input_start_repeat (self, KEY_DOWN);  }
    if (edge & 0x010) { input_push (self, KEY_PAD_START); }
    if (edge & 0x020) { input_push (self, KEY_PAD_A); }
    if (edge & 0x040) { input_push (self, KEY_PAD_B); }
    if (edge & 0x080) { input_push (self, KEY_PAD_X); }
    if (edge & 0x100) { input_push (self, KEY_PAD_Y); }
    if (edge & 0x200) { input_push (self, KEY_MINUS); input_start_repeat (self, KEY_MINUS); }
    if (edge & 0x400) { input_push (self, KEY_PLUS);  input_start_repeat (self, KEY_PLUS);  }

    if (released & 0x001) { input_stop_repeat (self, KEY_LEFT);  }
    if (released & 0x002) { input_stop_repeat (self, KEY_RIGHT); }
    if (released & 0x004) { input_stop_repeat (self, KEY_UP);    }
    if (released & 0x008) { input_stop_repeat (self, KEY_DOWN);  }
    if (released & 0x200) { input_stop_repeat (self, KEY_MINUS); }
    if (released & 0x400) { input_stop_repeat (self, KEY_PLUS);  }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// poll(): once per frame (a second call in the same frame does nothing). Gamepad 1 is
// left selected, as a cartridge expects to find it.
//
void input_poll (Input *self)
{
    int  now       = get_frame_counter ();
    int  delta     = 1;

    if (now       == self->frame)
    {
        return;
    }
    if (self->frame     >= 0)
    {
        delta      = now - self->frame;
    }
    self->frame          = now;

    if (self->kbd_on)
    {
        input_read_kbd (self, now);
    }
    if (self->pad_on)
    {
        input_read_pads (self);
    }

    select_gamepad (0);

    // a held key repeats
    if (self->repeating != 0)
    {
        self->repeat_age = self->repeat_age + delta;
        if (self->repeat_age >= self->repeat_due)
        {
            input_push (self, self->repeating);
            self->repeat_due = self->repeat_age + self->repeat_rate;
        }
    }
}

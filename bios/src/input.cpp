////////////////////////////////////////////////////////////////////////////////////////
//
// input.cpp - keys from a v32io keyboard and gamepads. See input.hpp.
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
void Input::init (Settings *settings)
{
    int  port      = 0;
    int  state     = 0;

    head           = 0;
    tail           = 0;
    repeating      = 0;
    repeat_age     = 0;
    repeat_due     = 0;
    frame          = -1;
    kbd_present    = FALSE;
    kbd_strobe     = 0;
    kbd_page       = 0;
    kbd_page_frame = 0;
    ctrl           = 0;
    last_code      = 0;
    last_pressed   = 0;
    last_raw       = 0;
    events         = 0;
    pad_held       = 0;

    configure (settings);

    if (kbd_on)
    {
        select_gamepad (kbd_port);
        if (gamepad_is_connected ())
        {
            kbd_present = TRUE;
            kbd_strobe  = read_controls () & KBD_STROBE;
        }
    }

    for (port      = 0;
         port     <  4;
         port      = port + 1)
    {
        if ((kbd_on == FALSE) || (port != kbd_port))
        {
            select_gamepad (port);
            if (gamepad_is_connected ())
            {
                state = state | read_controls ();
            }
        }
    }
    pad_held       = state;

    select_gamepad (0);
}

void Input::configure (Settings *settings)
{
    kbd_on         = settings->get (S_KBD);
    kbd_port       = settings->get (S_KBDPORT);
    pad_on         = settings->get (S_PADNAV);
    repeat_rate    = repeat_frames (settings->get (S_REPEAT));
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the queue (a ring; when it is full the newest key is dropped)
//
void Input::push (int key)
{
    int  next      = (tail + 1) % KEY_QUEUE;

    if (next      != head)
    {
        queue[tail] = key;
        tail        = next;
    }
}

int Input::get (void)
{
    int  key       = KEY_NONE;

    if (head      != tail)
    {
        key         = queue[head];
        head        = (head + 1) % KEY_QUEUE;
    }
    return key;
}

void Input::flush (void)
{
    head           = 0;
    tail           = 0;
    repeating      = 0;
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

void Input::start_repeat (int key)
{
    if (repeats (key))
    {
        repeating  = key;
        repeat_age = 0;
        repeat_due = REPEAT_DELAY;
    }
}

void Input::stop_repeat (int key)
{
    if (repeating == key)
    {
        repeating  = 0;
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// key_event(): one keyboard event, as the key code (the key, not the character it types)
//
// The modifier keys are not keys here: Ctrl is only counted. Ctrl+S and Ctrl+B are the
// shortcuts for SETUP and the boot menu; other Ctrl combinations do nothing.
//
void Input::key_event (int code, int pressed)
{
    int  key       = code;

    last_code      = code;
    last_pressed   = pressed;
    events         = events + 1;

    if ((code == KEY_LCTRL) || (code == KEY_RCTRL))
    {
        if (pressed)
        {
            ctrl   = ctrl + 1;
        }
        else if (ctrl > 0)
        {
            ctrl   = ctrl - 1;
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
        stop_repeat (key);
        return;
    }

    if (ctrl       >  0)
    {
        if (code   == 's')
        {
            push (KEY_SETUP);
        }
        else if (code == 'b')
        {
            push (KEY_BOOTMENU);
        }
        return;
    }

    push         (key);
    start_repeat (key);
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
void Input::read_kbd (int now)
{
    int  raw       = 0;
    int  side      = 0;
    int  code      = 0;

    select_gamepad (kbd_port);

    if (!gamepad_is_connected ())
    {
        kbd_present = FALSE;
        kbd_page    = 0;
        ctrl        = 0;
        repeating   = 0;
        return;
    }

    // just plugged in: its history starts over, and it shows every control released
    // whatever the device really holds
    if (kbd_present == FALSE)
    {
        kbd_present = TRUE;
        kbd_strobe  = 0;
        kbd_page    = 0;
    }

    raw            = read_controls ();
    last_raw       = raw;
    side           = raw & KBD_STROBE;

    if ((side     == 0) ||
        (side     == kbd_strobe))
    {
        return;
    }

    kbd_strobe     = side;
    code           = (raw >> KBD_CODE_SHIFT) & KBD_CODE_MASK;

    // a prefix is waiting: this event is its payload, whatever its code (one that waited
    // too long was lost with its payload: forget it)
    if (kbd_page  != 0)
    {
        if ((now - kbd_page_frame) <= KBD_PAGE_TIMEOUT)
        {
            kbd_page = 0;
            return;
        }
        kbd_page    = 0;
    }

    if ((code     == KEY_PAGE_HIGH) ||
        (code     == KEY_PAGE_LOW))
    {
        kbd_page       = code;
        kbd_page_frame = now;
    }
    else if (code  >  0)
    {
        key_event (code, (raw & KBD_PRESSED) != 0);
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// read_pads(): every gamepad port but the keyboard's, together, as one gamepad. A button
// that goes down becomes a key.
//
void Input::read_pads (void)
{
    int  port      = 0;
    int  state     = 0;
    int  edge      = 0;
    int  released  = 0;

    for (port      = 0;
         port     <  4;
         port      = port + 1)
    {
        if ((kbd_on == FALSE) || (port != kbd_port))
        {
            select_gamepad (port);
            if (gamepad_is_connected ())
            {
                state = state | read_controls ();
            }
        }
    }

    edge           = state & (~pad_held);
    released       = pad_held & (~state);
    pad_held       = state;

    if (edge & 0x001) { push (KEY_LEFT);  start_repeat (KEY_LEFT);  }
    if (edge & 0x002) { push (KEY_RIGHT); start_repeat (KEY_RIGHT); }
    if (edge & 0x004) { push (KEY_UP);    start_repeat (KEY_UP);    }
    if (edge & 0x008) { push (KEY_DOWN);  start_repeat (KEY_DOWN);  }
    if (edge & 0x010) { push (KEY_PAD_START); }
    if (edge & 0x020) { push (KEY_PAD_A); }
    if (edge & 0x040) { push (KEY_PAD_B); }
    if (edge & 0x080) { push (KEY_PAD_X); }
    if (edge & 0x100) { push (KEY_PAD_Y); }
    if (edge & 0x200) { push (KEY_MINUS); start_repeat (KEY_MINUS); }
    if (edge & 0x400) { push (KEY_PLUS);  start_repeat (KEY_PLUS);  }

    if (released & 0x001) { stop_repeat (KEY_LEFT);  }
    if (released & 0x002) { stop_repeat (KEY_RIGHT); }
    if (released & 0x004) { stop_repeat (KEY_UP);    }
    if (released & 0x008) { stop_repeat (KEY_DOWN);  }
    if (released & 0x200) { stop_repeat (KEY_MINUS); }
    if (released & 0x400) { stop_repeat (KEY_PLUS);  }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// poll(): once per frame (a second call in the same frame does nothing). Gamepad 1 is
// left selected, as a cartridge expects to find it.
//
void Input::poll (void)
{
    int  now       = get_frame_counter ();
    int  delta     = 1;

    if (now       == frame)
    {
        return;
    }
    if (frame     >= 0)
    {
        delta      = now - frame;
    }
    frame          = now;

    if (kbd_on)
    {
        read_kbd (now);
    }
    if (pad_on)
    {
        read_pads ();
    }

    select_gamepad (0);

    // a held key repeats
    if (repeating != 0)
    {
        repeat_age = repeat_age + delta;
        if (repeat_age >= repeat_due)
        {
            push       (repeating);
            repeat_due = repeat_age + repeat_rate;
        }
    }
}

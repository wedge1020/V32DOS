////////////////////////////////////////////////////////////////////////////////////////
//
// hardware.cpp - what is plugged in, and the clock
//
////////////////////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////////////////////
//
// read_port(): the instruction `IN R1, port` followed by a RET is written into a
// two-word buffer on the stack, and called. R1 is saved around it. (As in
// debuggerBIOS-ng.)
//
//   0x5C200000 = IN opcode (0x17 << 26) | destination R1 (1 << 21)
//   0x10000000 = RET
//
int read_port (int port)
{
    int  routine[2];
    int  entry          = 0;
    int  result         = 0;

    routine[0]          = 0x5C200000 | port;
    routine[1]          = 0x10000000;
    entry               = (int) &routine[0];

    asm
    {
        "PUSH R1"
        "MOV  R1,       {entry}"
        "CALL R1"
        "MOV  {result}, R1"
        "POP  R1"
    }

    return result;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// detect_card(): is there a memory card, and what does its signature say?
//
// The first 20 words of a card are its signature: whose data it holds, written by the
// game (or v32DOS: "V32DOS DISK V1"). All zeroes means a blank card. Reading card
// memory when there is no card is a memory error, so the card is only touched when
// the port says it is there.
//
void Hardware::detect_card (void)
{
    int  *card      = (int *) ADDR_MEMCARD;
    int   index     = 0;
    int   word      = 0;
    int   any       = 0;

    card_present    = (read_port (PORT_MEM_CONNECTED) != 0);
    card_blank      = TRUE;
    card_label[0]   = 0;
    card_parted     = FALSE;
    card_boot_words = 0;
    card_image      = FALSE;

    if (card_present == FALSE)
    {
        return;
    }

    for (index      = 0;
         index     <  20;
         index      = index + 1)
    {
        word        = card[index];
        if (word   != 0)
        {
            card_blank = FALSE;
        }

        // the label is the signature's text: stop at the first word that is not a
        // printable character (a game's signature may be anything at all)
        if ((any    == 0) &&
            (word   >= 32) &&
            (word   <  127))
        {
            card_label[index]     = word;
            card_label[index + 1] = 0;
        }
        else
        {
            any     = 1;
        }
    }

    read_card_layout ();
}

////////////////////////////////////////////////////////////////////////////////////////
//
// read_card_layout(): is this a partitioned V32DOS card (layout v4)? The card header alone
// says so (docs/BOOT.md): word 20 "V3DF", word 21 version 4, word 22 = 88 (the boot
// sector), word 23 its size (136 to 4096), and the sector begins with "V32B". Anything
// else is a plain volume, another program's card or a blank one: no settings block, no
// boot sector. The boot sector's word 3 is the boot image's size: 0 means there is none.
//
void Hardware::read_card_layout (void)
{
    int  *card      = (int *) ADDR_MEMCARD;

    card_parted     = FALSE;
    card_boot_words = 0;
    card_image      = FALSE;

    if ((card[20] == CARD_MAGIC) &&
        (card[21] == CARD_VERSION_PART) &&
        (card[22] == CARD_BOOT_AT) &&
        (card[23] >= CARD_BOOT_HEADER) &&
        (card[23] <= CARD_BOOT_AREA) &&
        (card[CARD_BOOT_AT] == CARD_BOOT_MAGIC))
    {
        card_parted     = TRUE;
        card_boot_words = card[23];
        card_image      = (card[CARD_BOOT_AT + 3] > 0);
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// detect(): look at the cartridge slot, the card slot and the four gamepad ports
//
void Hardware::detect (void)
{
    int  port       = 0;

    cart_present    = (read_port (PORT_CAR_CONNECTED) != 0);
#ifdef TEST_NO_CART
    cart_present    = FALSE;       // for testing the 'no bootable device' path
#endif
    cart_words      = 0;
    cart_textures   = 0;
    cart_sounds     = 0;
    if (cart_present)
    {
        cart_words      = read_port (PORT_CAR_ROMSIZE);
        cart_textures   = read_port (PORT_CAR_TEXTURES);
        cart_sounds     = read_port (PORT_CAR_SOUNDS);
    }

    detect_card ();

    for (port       = 0;
         port      <  4;
         port       = port + 1)
    {
        select_gamepad (port);
        pad_present[port] = (gamepad_is_connected () != 0);
    }
    select_gamepad (0);
}

////////////////////////////////////////////////////////////////////////////////////////
//
// Clock::read(): the date is the year and the days elapsed in it (counted from 0), the
// time the seconds since midnight. time.h's own translate_date() takes a C struct that
// the C++ subset cannot name, so it is done here.
//
void Clock::read ()
{
    int   date      = get_date ();
    int   seconds_in_day = get_time ();
    int   days      = date & 0x0000FFFF;
    int   leap      = 0;
    int   length    = 0;
    int   m         = 0;
    int   y         = 0;

    year            = date >> 16;
    leap            = (((year % 4) == 0) && ((year % 100) != 0)) || ((year % 400) == 0);

    month           = 1;
    for (m          = 1;
         m         <= 12;
         m          = m + 1)
    {
        length      = 31;
        if ((m == 4) || (m == 6) || (m == 9) || (m == 11))
        {
            length  = 30;
        }
        if (m      == 2)
        {
            length  = 28 + leap;
        }
        if ((days  <  length) || (m == 12))
        {
            month   = m;
            break;
        }
        days        = days - length;
    }
    day             = days + 1;

    hours           = seconds_in_day / 3600;
    minutes         = (seconds_in_day % 3600) / 60;
    seconds         = seconds_in_day % 60;

    // day of the week (Sakamoto's method; 0 = Sunday)
    y               = year;
    if (month      <  3)
    {
        y           = y - 1;
    }
    switch (month)
    {
        case 1:   weekday = 0; break;
        case 2:   weekday = 3; break;
        case 3:   weekday = 2; break;
        case 4:   weekday = 5; break;
        case 5:   weekday = 0; break;
        case 6:   weekday = 3; break;
        case 7:   weekday = 5; break;
        case 8:   weekday = 1; break;
        case 9:   weekday = 4; break;
        case 10:  weekday = 6; break;
        case 11:  weekday = 2; break;
        default:  weekday = 4; break;
    }
    weekday         = (y + (y / 4) - (y / 100) + (y / 400) + weekday + day) % 7;
}

int *weekday_name (int weekday)
{
    switch (weekday)
    {
        case 0:  return "Sun";
        case 1:  return "Mon";
        case 2:  return "Tue";
        case 3:  return "Wed";
        case 4:  return "Thu";
        case 5:  return "Fri";
    }
    return "Sat";
}

void clock_date_text (Clock *clock, int format, Text *out)
{
    if (format == 1)
    {
        out->dec2 (clock->day);
        out->add  ('/');
        out->dec2 (clock->month);
        out->add  ('/');
        out->dec4 (clock->year);
    }
    else if (format == 2)
    {
        out->dec4 (clock->year);
        out->add  ('-');
        out->dec2 (clock->month);
        out->add  ('-');
        out->dec2 (clock->day);
    }
    else
    {
        out->dec2 (clock->month);
        out->add  ('/');
        out->dec2 (clock->day);
        out->add  ('/');
        out->dec4 (clock->year);
    }
}

void clock_time_text (Clock *clock, int format, Text *out)
{
    int  hours     = clock->hours;

    if (format     == 1)
    {
        hours      = hours % 12;
        if (hours  == 0)
        {
            hours  = 12;
        }
    }

    out->dec2 (hours);
    out->add  (':');
    out->dec2 (clock->minutes);
    out->add  (':');
    out->dec2 (clock->seconds);

    if (format     == 1)
    {
        if (clock->hours >= 12)
        {
            out->str (" PM");
        }
        else
        {
            out->str (" AM");
        }
    }
}

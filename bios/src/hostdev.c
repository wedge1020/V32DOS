////////////////////////////////////////////////////////////////////////////////////////
//
// hostdev.c - the v32dev mailbox and its host disks, read only
//
// The mailbox is in the last 16384 words of the memory card, which the console maps at
// 0x30000000: the header, then for each of 4 channels a part the host writes and a part
// the cartridge writes (a 2024-word ring each way). A host disk is a channel of class
// "block": it announces its sector size and count in its descriptor, and answers READ
// requests ([3][1][tag, sector, count] -> [2 + count * words][129][tag, status, data]).
// A request takes at least one frame: the emulator keeps the region in step with the
// host's file once a frame.
//
// The BIOS only looks (hostdev_probe changes nothing on the card) and reads (opening a
// channel and sending requests writes our part of the mailbox, as any program does).
// Waiting for a reply draws a one-line screen of its own and ESC gives up.
//
////////////////////////////////////////////////////////////////////////////////////////

void hostdev_init (HostDev *self)
{
    int  c         = 0;

    self->frame    = -1;
    self->mailbox  = FALSE;
    self->live     = FALSE;
    self->beat     = 0;
    self->still    = 0;
    self->tag      = 0;
    self->dirty    = FALSE;
    self->abort    = FALSE;
    self->message  = "";
    for (c = 0; c < HD_CHANNELS; c = c + 1)
    {
        self->state[c]        = HD_NONE;
        self->host_beat[c]    = 0;
        self->host_still[c]   = 0;
        self->type[c]         = 0;
        self->sector_words[c] = 0;
        self->sectors[c]      = 0;
        self->flags[c]        = 0;
        self->max_sectors[c]  = 0;
        self->session[c]      = -1;
    }
}

////////////////////////////////////////////////////////////////////////////////////////
//
// probe(): look at the mailbox for this frame (more calls in the same frame do nothing)
//
// Live means: a header that says DEV1 and an emulator heartbeat (header word 9, memory
// only) that moves; a stock emulator can show the header but never changes the beat.
// A channel is ready when the host flag is set, its own heartbeat moved within 120 calls,
// and it announced a type.
//
void hostdev_probe (HostDev *self)
{
    int  *header    = (int *) HD_HEADER;
    int  *part      = (int *) 0;
    int   frame     = get_frame_counter ();
    int   c         = 0;
    int   beat      = 0;

    if (frame == self->frame)
    {
        return;
    }
    self->frame     = frame;
    self->mailbox   = FALSE;
    self->live      = FALSE;
    for (c = 0; c < HD_CHANNELS; c = c + 1)
    {
        self->state[c] = HD_NONE;
    }
    if (read_port (PORT_MEM_CONNECTED) == 0)
    {
        return;
    }

    beat            = header[9];
    if (beat       != self->beat)
    {
        self->beat  = beat;
        self->still = 0;
    }
    else
    {
        self->still = self->still + 1;
    }
    self->beats     = beat;
    self->mailbox   = ((header[0] == HD_MAGIC) && (header[1] == 1) && (header[3] == HD_CHANNELS) &&
                       (header[4] == HD_PART));
    self->live      = (self->mailbox && (self->still < HD_EMU_STILL));
    if (self->live == FALSE)
    {
        return;
    }

    for (c = 0; c < HD_CHANNELS; c = c + 1)
    {
        part        = (int *) (HD_HOST + (c * HD_PART));
        if (part[2] != self->host_beat[c])
        {
            self->host_beat[c]  = part[2];
            self->host_still[c] = 0;
        }
        else
        {
            self->host_still[c] = self->host_still[c] + 1;
        }
        self->type[c]           = part[0];
        self->sector_words[c]   = part[8];
        self->sectors[c]        = part[9];
        self->flags[c]          = part[10];
        self->max_sectors[c]    = part[11];
        if ((self->sector_words[c] > 0) && ((self->max_sectors[c] * self->sector_words[c]) > (HD_MSGMAX - 4)))
        {
            self->max_sectors[c] = (HD_MSGMAX - 4) / self->sector_words[c];    // the reply has to fit the ring
        }
        self->state[c]          = HD_NOHOST;
        if (((part[1] & 1) != 0) && (self->host_still[c] < HD_HOST_STILL) && (part[0] != 0))
        {
            self->state[c]      = HD_READY;
        }
    }
}

// a channel that is a disk we can read: a block device in word mode
int hostdev_is_disk (HostDev *self, int c)
{
    return ((self->state[c] == HD_READY) &&
            ((self->type[c] >> 24) == HD_CLASS_BLOCK) &&
            ((self->flags[c] & HD_FLAG_BYTES) == 0) &&
            (self->sector_words[c] > 0) && (self->sectors[c] > 0));
}

// the first channel with a readable disk, or -1
int hostdev_disk (HostDev *self)
{
    int  c         = 0;

    for (c = 0; c < HD_CHANNELS; c = c + 1)
    {
        if (hostdev_is_disk (self, c))
        {
            return c;
        }
    }
    return -1;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// one frame of waiting: a message on a screen of its own, the host's answer arrives
// between frames. ESC / BACKSPACE set `abort`.
//
static void hostdev_wait_frame (Bios *bios)
{
    HostDev *self   = &bios->host;
    int      key    = 0;
    int      width  = ui_length (self->message) + 8;

    bios_new_frame (bios);
    key             = menu_key (input_get (&bios->input));
    while (key != KEY_NONE)
    {
        if (key == KEY_ESCAPE)
        {
            self->abort = TRUE;
        }
        key         = menu_key (input_get (&bios->input));
    }
    ui_clear  (COLOR_BG_DEEP);
    ui_cells  ((COLS - width) / 2, 6, width, 5, COLOR_BAR);
    ui_frame  ((COLS - width) / 2, 6, width, 5, COLOR_TEXT);
    ui_center (8, self->message, COLOR_TEXT);
    ui_center (9, "ESC gives up", COLOR_VALUE);
    end_frame ();
    hostdev_probe (self);
}

// wait up to `frames` frames for a readable disk. TRUE if there is one.
int hostdev_wait_disk (Bios *bios, int frames)
{
    HostDev *self   = &bios->host;
    int      left   = frames;

    self->abort     = FALSE;
    hostdev_probe (self);
    while (TRUE)
    {
        if (hostdev_disk (self) >= 0)
        {
            return TRUE;
        }
        if ((self->mailbox == FALSE) || ((self->live == FALSE) && (self->still >= HD_EMU_STILL)) ||
            (left <= 0) || self->abort)
        {
            return FALSE;
        }
        left        = left - 1;
        hostdev_wait_frame (bios);
    }
    return FALSE;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// the rings. We own the head of ours and the tail of the host's.
//
// open(): each side moves the ring end it owns, so what an earlier run left is dropped
//
static void hostdev_open (HostDev *self, int c)
{
    int  *host      = (int *) (HD_HOST + (c * HD_PART));
    int  *cart      = (int *) (HD_CART + (c * HD_PART));
    int   head      = host[3];
    int   tail      = host[4];

    if ((head < 0) || (head >= HD_RING))
    {
        head        = 0;
    }
    if ((tail < 0) || (tail >= HD_RING))
    {
        tail        = 0;
    }
    cart[2]         = head;                 // h2c_tail := h2c_head
    cart[1]         = tail;                 // c2h_head := c2h_tail
    cart[0]         = 1;                    // opened
    cart[4]         = cart[4] + 1;          // our session
    self->session[c] = host[5];
}

// READ `count` sectors from `sector`: the reply words are left at HD_REPLY (tag, status,
// data). TRUE if the host said ok. Gives up after HD_TIMEOUT frames, or on ESC.
static int hostdev_request (Bios *bios, int c, int sector, int count)
{
    HostDev *self   = &bios->host;
    int  *host      = (int *) (HD_HOST + (c * HD_PART));
    int  *cart      = (int *) (HD_CART + (c * HD_PART));
    int  *ring      = cart + HD_CTRL;
    int  *hring     = host + HD_CTRL;
    int  *reply     = (int *) HD_REPLY;
    int   head      = 0;
    int   tail      = 0;
    int   p         = 0;
    int   size      = 0;
    int   avail     = 0;
    int   i         = 0;
    int   deadline  = 0;

    hostdev_probe (self);
    if (self->state[c] != HD_READY)
    {
        return FALSE;
    }
    if ((self->session[c] < 0) || (self->session[c] != host[5]))
    {
        hostdev_open (self, c);              // the first time, or the host restarted
    }
    self->dirty     = TRUE;
    self->tag       = self->tag + 1;

    // [3][1][tag, sector, count]; the head last, so that the message appears whole
    head            = cart[1];
    tail            = host[4];
    avail           = tail - head - 1;
    if (avail < 0)
    {
        avail       = avail + HD_RING;
    }
    if (avail < 5)
    {
        return FALSE;
    }
    ring[head]      = 3;
    head            = (head + 1) % HD_RING;
    ring[head]      = 1;
    head            = (head + 1) % HD_RING;
    ring[head]      = self->tag;
    head            = (head + 1) % HD_RING;
    ring[head]      = sector;
    head            = (head + 1) % HD_RING;
    ring[head]      = count;
    head            = (head + 1) % HD_RING;
    cart[1]         = head;

    deadline        = get_frame_counter () + HD_TIMEOUT;
    while (TRUE)
    {
        hostdev_wait_frame (bios);
        if ((self->state[c] != HD_READY) || self->abort || (self->session[c] != host[5]))
        {
            return FALSE;
        }

        tail        = cart[2];
        avail       = host[3] - tail;
        if (avail < 0)
        {
            avail   = avail + HD_RING;
        }
        while (avail >= 2)
        {
            size    = hring[tail];
            p       = (tail + 1) % HD_RING;
            if ((size < 0) || ((size + 2) > avail) || (size > HD_RING))
            {
                cart[2] = (tail + avail) % HD_RING;    // garbage: drop all of it
                break;
            }
            if ((hring[p] == 129) && (size >= 2) && (hring[(p + 1) % HD_RING] == self->tag))
            {
                p   = (p + 1) % HD_RING;
                for (i = 0; i < size; i = i + 1)
                {
                    reply[i] = hring[p];
                    p        = (p + 1) % HD_RING;
                }
                cart[2]      = p;
                if ((reply[1] != 0) || (size != (2 + (count * self->sector_words[c]))))
                {
                    return FALSE;
                }
                return TRUE;
            }
            tail    = (tail + size + 2) % HD_RING;     // a late reply to something else: skip it
            cart[2] = tail;
            avail   = avail - (size + 2);
        }
        if ((get_frame_counter () - deadline) >= 0)
        {
            return FALSE;
        }
    }
    return FALSE;
}

// n words from word `offset` of the disk on channel c. TRUE if all of them were read.
int hostdev_read (Bios *bios, int c, int offset, int *destination, int n)
{
    HostDev *self   = &bios->host;
    int  *reply     = (int *) HD_REPLY;
    int   sw        = self->sector_words[c];
    int   sector    = 0;
    int   skip      = 0;
    int   count     = 0;
    int   take      = 0;
    int   i         = 0;

    sound_hdd_access (&bios->sound);
    self->abort     = FALSE;
    while (n > 0)
    {
        sector      = offset / sw;
        skip        = offset - (sector * sw);
        count       = (skip + n + sw - 1) / sw;
        if (count   > self->max_sectors[c])
        {
            count   = self->max_sectors[c];
        }
        if (count   < 1)
        {
            return FALSE;
        }
        if (hostdev_request (bios, c, sector, count) == FALSE)
        {
            return FALSE;
        }
        take        = (count * sw) - skip;
        if (take    > n)
        {
            take    = n;
        }
        for (i = 0; i < take; i = i + 1)
        {
            destination[i] = reply[2 + skip + i];
        }
        destination = destination + take;
        offset      = offset + take;
        n           = n - take;
    }
    return TRUE;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// what the mailbox looks like, in words: `line` gets the text, the return value is a color
// class: 0 nothing there (grey), 1 something is wrong or missing (warning), 2 a host serves (ok)
//
int hostdev_summary (HostDev *self, Text *line)
{
    int  c         = 0;
    int  disks     = 0;
    int  served    = 0;

    if (read_port (PORT_MEM_CONNECTED) == 0)
    {
        text_str (line, "no memory card");
        return 0;
    }
    if (self->mailbox == FALSE)
    {
        text_str (line, "no mailbox on card");
        return 0;
    }
    if (self->live == FALSE)
    {
        text_str (line, "mailbox, no emulator");
        return 1;
    }
    for (c = 0; c < HD_CHANNELS; c = c + 1)
    {
        if (hostdev_is_disk (self, c))
        {
            disks   = disks + 1;
        }
        if (self->state[c] == HD_READY)
        {
            served  = served + 1;
        }
    }
    if (served == 0)
    {
        text_str (line, "live, no host");
        return 1;
    }
    text_str (line, "live: ");
    text_dec (line, served);
    text_str (line, " ch, ");
    text_dec (line, disks);
    text_str (line, disks == 1 ? " disk" : " disks");
    return 2;
}

////////////////////////////////////////////////////////////////////////////////////////
//
// layout(): how the disk on channel c is laid out, read from its first 224 words (the card
// header and the boot sector's table, docs/BOOT.md). info[]:
//   0 kind: HL_*     1 boot sector words     2 boot image words (0: none)    3 boot image version
//   4 volumes (type 1 entries, at most 8)    5 first volume's length ...     6.. up to four lengths
//
#define  HL_NOT_READ             0
#define  HL_FAILED               1             // the host did not answer
#define  HL_BLANK                2             // all zeroes
#define  HL_FOREIGN              3             // not a V32DOS disk
#define  HL_PLAIN                4             // one V32DFS volume over all of it
#define  HL_PARTITIONED          5             // layout v4
#define  HL_DAMAGED              6             // says v4, but the boot sector is not right
#define  HL_INFO_WORDS           12

void hostdev_layout (Bios *bios, int c, int *info)
{
    int  *buffer    = (int *) HD_SCRATCH;
    int   i         = 0;
    int   any       = 0;
    int   at        = 0;
    int  *entry     = (int *) 0;

    for (i = 0; i < HL_INFO_WORDS; i = i + 1)
    {
        info[i]     = 0;
    }
    bios->host.message = "Reading the host disk ...";
    if (hostdev_read (bios, c, 0, buffer, 224) == FALSE)
    {
        info[0]     = HL_FAILED;
        return;
    }
    for (i = 0; i < 24; i = i + 1)
    {
        if (buffer[i] != 0)
        {
            any     = 1;
        }
    }
    if (any        == 0)
    {
        info[0]     = HL_BLANK;
        return;
    }
    if (buffer[20] != CARD_MAGIC)
    {
        info[0]     = HL_FOREIGN;
        return;
    }
    if (buffer[21] != CARD_VERSION_PART)
    {
        info[0]     = HL_PLAIN;
        return;
    }
    if ((buffer[22] != CARD_BOOT_AT) || (buffer[23] < CARD_BOOT_HEADER) || (buffer[23] > CARD_BOOT_AREA) ||
        (buffer[CARD_BOOT_AT] != CARD_BOOT_MAGIC))
    {
        info[0]     = HL_DAMAGED;
        return;
    }
    info[0]         = HL_PARTITIONED;
    info[1]         = buffer[23];
    info[2]         = buffer[CARD_BOOT_AT + 3];
    info[3]         = buffer[CARD_BOOT_AT + 1];
    entry           = bios_boot_area (buffer + CARD_BOOT_AT, bios->host.sectors[c] * bios->host.sector_words[c]);
    if (entry      != (int *) 0)
    {
        info[11]    = entry[2] - CARD_IMG_HEADER;           // room for an image in the boot image area
        if (info[2] <= 0)
        {
            // none in the boot sector: has the area one? (buffer[] is read again, only the table is kept)
            at      = entry[1];
            if (hostdev_read (bios, c, at, buffer + 512, CARD_IMG_HEADER) == TRUE)
            {
                if ((buffer[512] == CARD_BOOT_MAGIC) && (buffer[515] > 0) && (buffer[515] <= info[11]))
                {
                    info[2] = buffer[515];
                    info[3] = buffer[513];
                    info[10] = 1;
                }
            }
            for (i = 0; i < 16; i = i + 1)
            {
                if ((buffer + CARD_BOOT_AT + CARD_PART_AT + (i * CARD_PART_WORDS)) == entry)
                {
                    info[10] = info[10] * (i + 1);
                }
            }
        }
    }
    for (i = 0; i < 16; i = i + 1)
    {
        entry       = buffer + CARD_BOOT_AT + 8 + (i * 8);
        if (entry[0] == 1)
        {
            if (info[4] < 4)
            {
                info[6 + info[4]] = entry[2];
            }
            info[4] = info[4] + 1;
        }
    }
}

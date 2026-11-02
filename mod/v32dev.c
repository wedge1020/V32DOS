/* ****************************************************************************
 *  v32dev.c -- V32DEV.SYS, host disks for V32DOS: a LOADABLE DRIVER MODULE
 *  (C:\V32DEV.SYS), loaded by DEVICE=V32DEV.SYS in CONFIG.SYS or by the V32DEV
 *  command.
 *
 *  v32dev is a mailbox in the last 16384 words of the memory card, kept in step
 *  with the card file by a patched emulator while a host program
 *  (v32io's tools/v32dev.py serve) answers on the other side; see docs/V32DEV.md
 *  and v32io's docs/v32dev/PROTOCOL.md (version 1). Each of its four channels can
 *  be a block device: a file on the host served as sectors. This driver makes
 *  every block channel in word mode a DISK: of V32DOS (DISK:, DISK2: ... in channel
 *  order; D:, D2: ...), through os->disk_register. The file is a V32DFS volume image
 *  (`v32mem format` makes one) and the host can edit it with v32mem in between.
 *
 *  This is the program side of the protocol, written for V32DOS (no malloc, one
 *  request in flight): the layout, the channel states, the open handshake, the
 *  rings and the storage messages READ (1), WRITE (2) and FLUSH (3) of
 *  PROTOCOL.md sections 2 to 4.1. A request and its reply take at least one
 *  frame, so a disk call ends frames while it waits (and reads the keyboard device
 *  each frame, which offers one event a frame).
 *
 *      V32DEV           look at the mailbox, make a DISK: of every channel that serves one
 *                       now, say what each channel is
 * ****************************************************************************/

#include "dosmod.h"
#include "modio.h"
#include "time.h"

/* ---- the mailbox (card memory) ---------------------------------------------- */

#define MB_HEADER    0x3003C000
#define MB_HOST      0x3003C040          /* the host's parts, written by the host */
#define MB_CART      0x3003E020          /* ...and ours */
#define MB_MAGIC     0x31564544          /* "DEV1" */
#define MB_CHANNELS  4
#define MB_PART      2040
#define MB_CTRL      16
#define MB_RING      2024
#define MB_MSGMAX    2020

#define H_TYPE       0                   /* host part: control words */
#define H_FLAGS      1
#define H_BEAT       2
#define H_H2C_HEAD   3
#define H_C2H_TAIL   4
#define H_SESSION    5
#define H_STATUS     6
#define H_DESC       8
#define C_FLAGS      0                   /* our part: control words */
#define C_C2H_HEAD   1
#define C_H2C_TAIL   2
#define C_SESSION    4

#define CLASS_BLOCK  1
#define ST_READY     1                   /* the host's status bits */

#define S_NOCARD     0                   /* channel states */
#define S_NOEMU      1
#define S_NOHOST     2
#define S_READY      4

#define EMU_STILL    3                   /* frames without an emulator heartbeat: no patch */
#define HOST_STILL   120                 /* ...without a host heartbeat: the host is gone */
#define TIMEOUT      300                 /* frames to wait for a reply */

#define OP_READ      1
#define OP_WRITE     2
#define OP_FLUSH     3
#define DESC_SECTOR_WORDS 0
#define DESC_SECTORS      1
#define DESC_FLAGS        2
#define DESC_MAX          3
#define FLAG_RDONLY  1
#define FLAG_BYTES   2

struct chan {
    int state;                           /* S_ */
    int host_beat;
    int host_still;
    int session;                         /* the host's, when the channel became ready */
    int reset;                           /* the host restarted: what was in flight is lost */
    int type;                            /* what the host announced */
    int sector_words;                    /* the descriptor: words in a sector */
    int sectors;                         /* ...sectors */
    int flags;                           /* ...FLAG_ bits */
    int max_sectors;                     /* ...most sectors in a request (clamped to the ring) */
    int tag;
    int disk;                            /* the DISKn: device number it is, -1: none */
    int words;                           /* the size it was registered with */
    int changed;                         /* the host (re)started serving the channel since V32DOS looked */
};

static struct chan ch[MB_CHANNELS];
static struct dos_disk disks[MB_CHANNELS];
static struct dos_driver v32dev_driver;
static char *names[MB_CHANNELS] = {
    "v32dev channel 0", "v32dev channel 1", "v32dev channel 2", "v32dev channel 3"
};
static int mb_frame = -1;                /* the frame of the last probe */
static int emu_beat;
static int emu_still = EMU_STILL;
static int mb_live;                      /* the emulator keeps the mailbox: header valid, beat moving */
static int *no_data;                     /* a null pointer: v32c++ does not take a literal 0 for one */
static int rbuf[MB_RING + 8];            /* the reply of a request */
static int wbuf[MB_RING + 8];            /* a sector range being patched for a write */

static int *host_part(int c) { return (int *)(MB_HOST + c * MB_PART); }
static int *cart_part(int c) { return (int *)(MB_CART + c * MB_PART); }

/* ---- probing: the state of the channels, once a frame -------------------------- */

/* open the channel: each side moves the ring end it owns, so whatever an earlier run left is dropped */
static void ch_open(int c)
{
    int *h = host_part(c);
    int *k = cart_part(c);
    int head = h[H_H2C_HEAD];
    int tail = h[H_C2H_TAIL];

    k[C_H2C_TAIL] = (head >= 0 && head < MB_RING) ? head : 0;
    k[C_C2H_HEAD] = (tail >= 0 && tail < MB_RING) ? tail : 0;
    k[C_FLAGS] = 1;
    k[C_SESSION] = k[C_SESSION] + 1;
    ch[c].session = h[H_SESSION];
    ch[c].type = h[H_TYPE];
    ch[c].sector_words = h[H_DESC + DESC_SECTOR_WORDS];
    ch[c].sectors = h[H_DESC + DESC_SECTORS];
    ch[c].flags = h[H_DESC + DESC_FLAGS];
    ch[c].max_sectors = h[H_DESC + DESC_MAX];
    if (ch[c].disk >= 0)
        ch[c].changed = 1;               /* a host came back: it may serve another image */
}

/* look at the mailbox for this frame (more calls in the same frame do nothing) */
static void mb_probe(void)
{
    int frame = get_frame_counter();
    int *hd = (int *)MB_HEADER;
    int c, beat, att, before, head, tail, st;
    int *h;
    int *k;

    if (frame == mb_frame)
        return;
    mb_frame = frame;
    if (!os->card_present()) {
        for (c = 0; c < MB_CHANNELS; c++) {
            if (ch[c].state == S_READY)
                ch[c].reset = 1;
            ch[c].state = S_NOCARD;
        }
        mb_live = 0;
        return;
    }
    beat = hd[9];                        /* the emulator's heartbeat: memory only, +1 a frame */
    if (beat != emu_beat) {
        emu_beat = beat;
        emu_still = 0;
    } else {
        emu_still++;
    }
    mb_live = hd[0] == MB_MAGIC && hd[1] == 1 && hd[3] == MB_CHANNELS && hd[4] == MB_PART &&
              emu_still < EMU_STILL;
    for (c = 0; c < MB_CHANNELS; c++) {
        before = ch[c].state;
        h = host_part(c);
        k = cart_part(c);
        if (!mb_live) {
            st = S_NOEMU;
        } else {
            beat = h[H_BEAT];
            if (beat != ch[c].host_beat) {
                ch[c].host_beat = beat;
                ch[c].host_still = 0;
            } else {
                ch[c].host_still++;
            }
            att = (h[H_FLAGS] & 1) != 0 && ch[c].host_still < HOST_STILL && h[H_TYPE] != 0;
            st = att ? S_READY : S_NOHOST;
        }
        ch[c].state = st;
        if (st == S_READY) {
            if (before != S_READY) {
                ch_open(c);
            } else if (h[H_SESSION] != ch[c].session) {
                head = h[H_H2C_HEAD];            /* the host restarted: the rings are stale */
                tail = h[H_C2H_TAIL];
                if (head >= 0 && head < MB_RING)
                    k[C_H2C_TAIL] = head;
                if (tail >= 0 && tail < MB_RING)
                    k[C_C2H_HEAD] = tail;
                ch[c].session = h[H_SESSION];
                ch[c].type = h[H_TYPE];
                ch[c].sector_words = h[H_DESC + DESC_SECTOR_WORDS];
                ch[c].sectors = h[H_DESC + DESC_SECTORS];
                ch[c].flags = h[H_DESC + DESC_FLAGS];
                ch[c].max_sectors = h[H_DESC + DESC_MAX];
                ch[c].reset = 1;
                if (ch[c].disk >= 0)
                    ch[c].changed = 1;   /* the host restarted: it may serve another image */
            }
        } else if (before == S_READY) {
            ch[c].reset = 1;
        }
    }
}

/* one frame passes (the host answers between frames); the keyboard device is read meanwhile.
 * What has been printed is flushed first: the terminal draws only on a flush, and this driver
 * loads from CONFIG.SYS, in the middle of the banner, so without it the screen stays black for
 * as long as the host takes to answer. */
static void wait_frame(void)
{
    os->kbd_poll();
    os->flush();
    end_frame();
    mb_probe();
}

/* ---- the rings and messages ------------------------------------------------------ */

/* words that fit in our ring (cart to host) */
static int ring_space(int c)
{
    int head = cart_part(c)[C_C2H_HEAD];
    int tail = host_part(c)[H_C2H_TAIL];
    int n;

    if (head < 0 || head >= MB_RING || tail < 0 || tail >= MB_RING) {
        cart_part(c)[C_C2H_HEAD] = (tail >= 0 && tail < MB_RING) ? tail : 0;
        return 0;
    }
    n = tail - head - 1;
    if (n < 0)
        n += MB_RING;
    return n;
}

/* words waiting in the host's ring */
static int ring_avail(int c)
{
    int head = host_part(c)[H_H2C_HEAD];
    int tail = cart_part(c)[C_H2C_TAIL];
    int n;

    if (head < 0 || head >= MB_RING || tail < 0 || tail >= MB_RING) {
        cart_part(c)[C_H2C_TAIL] = (head >= 0 && head < MB_RING) ? head : 0;
        return 0;
    }
    n = head - tail;
    if (n < 0)
        n += MB_RING;
    return n;
}

/* put n words (from a, then b) at slot `head` of our ring; returns the new head */
static int ring_put(int c, int head, int *a, int n)
{
    int *ring = cart_part(c) + MB_CTRL;
    int i;

    for (i = 0; i < n; i++) {
        ring[head] = a[i];
        head++;
        if (head >= MB_RING)
            head = 0;
    }
    return head;
}

/* one message: [N][opcode][N words]. 1 if it was sent. */
static int msg_send(int c, int op, int *a, int na, int *b, int nb)
{
    int total = na + nb;
    int info[2];
    int head;

    if (total > MB_MSGMAX || ring_space(c) < total + 2)
        return 0;
    info[0] = total;
    info[1] = op;
    head = cart_part(c)[C_C2H_HEAD];
    head = ring_put(c, head, info, 2);
    if (na > 0)
        head = ring_put(c, head, a, na);
    if (nb > 0)
        head = ring_put(c, head, b, nb);
    cart_part(c)[C_C2H_HEAD] = head;         /* the head last: a message appears whole */
    return 1;
}

/* the next message of the host: its size and, in *op, its opcode; the words go to dst (max words).
 * -1: none yet. A message that does not fit or does not hold together is dropped (the ring is
 * emptied). */
static int msg_recv(int c, int *op, int *dst, int max)
{
    int avail = ring_avail(c);
    int *ring = host_part(c) + MB_CTRL;
    int tail, size, i, p;

    if (avail < 2)
        return -1;
    tail = cart_part(c)[C_H2C_TAIL];
    size = ring[tail];
    p = tail + 1;
    if (p >= MB_RING)
        p = 0;
    *op = ring[p];
    if (size < 0 || size > MB_MSGMAX || size + 2 > avail || size > max) {
        tail += avail;                       /* garbage, or too big for us: drop everything there is */
        if (tail >= MB_RING)
            tail -= MB_RING;
        cart_part(c)[C_H2C_TAIL] = tail;
        return -1;
    }
    p++;
    if (p >= MB_RING)
        p = 0;
    for (i = 0; i < size; i++) {
        dst[i] = ring[p];
        p++;
        if (p >= MB_RING)
            p = 0;
    }
    cart_part(c)[C_H2C_TAIL] = p;
    return size;
}

/* ---- storage requests -------------------------------------------------------------- */

/* Send a request (READ: sector, count; WRITE: sector, count, data[n]; FLUSH) and wait for its reply.
 * 1 if the host said ok (for READ the reply words are in rbuf[2...]), else 0. */
static int st_request(int c, int op, int sector, int count, int *data, int n)
{
    int req[3];
    int tag, size, opcode, deadline, nreq;

    mb_probe();
    if (ch[c].state != S_READY)
        return 0;
    ch[c].reset = 0;
    ch[c].tag++;
    tag = ch[c].tag;
    req[0] = tag;
    req[1] = sector;
    req[2] = count;
    nreq = op == OP_FLUSH ? 1 : 3;
    if (!msg_send(c, op, req, nreq, data, n))
        return 0;
    deadline = get_frame_counter() + TIMEOUT;
    for (;;) {
        wait_frame();                        /* the host answers between frames */
        if (ch[c].state != S_READY || ch[c].reset)
            return 0;
        for (;;) {
            size = msg_recv(c, &opcode, rbuf, MB_RING);
            if (size < 0)
                break;
            if (size >= 2 && rbuf[0] == tag && opcode == op + 128) {
                if (rbuf[1] != 0)
                    return 0;
                if (op == OP_READ && size != 2 + count * ch[c].sector_words)
                    return 0;
                return 1;
            }                                /* a late reply to an earlier request: ignored */
        }
        if (get_frame_counter() - deadline >= 0) {
            printf("V32DEV: channel %d: the host did not answer in %d frames\n", c, TIMEOUT);
            return 0;
        }
    }
}

/* ---- the DISK: calls V32DOS makes -------------------------------------------------------- */

/* n words from word `off` of the disk */
static int dsk_read(int id, int *dst, int off, int n)
{
    int sw = ch[id].sector_words;
    int ms = ch[id].max_sectors;
    int s, o, cnt, take, i;

    while (n > 0) {
        s = off / sw;
        o = off - s * sw;
        cnt = (o + n + sw - 1) / sw;
        if (cnt > ms)
            cnt = ms;
        if (!st_request(id, OP_READ, s, cnt, no_data, 0))
            return 0;
        take = cnt * sw - o;
        if (take > n)
            take = n;
        for (i = 0; i < take; i++)
            dst[i] = rbuf[2 + o + i];
        dst += take;
        off += take;
        n -= take;
    }
    return 1;
}

/* n words to word `off` of the disk; the sectors at the ends that are only partly ours are read first */
static int dsk_write(int id, int *src, int off, int n)
{
    int sw = ch[id].sector_words;
    int ms = ch[id].max_sectors;
    int s, o, cnt, take, span, i;
    int *data;

    while (n > 0) {
        s = off / sw;
        o = off - s * sw;
        cnt = (o + n + sw - 1) / sw;
        if (cnt > ms)
            cnt = ms;
        span = cnt * sw;
        take = span - o;
        if (take > n)
            take = n;
        if (o == 0 && take == span) {
            data = src;                      /* whole sectors: straight from the caller */
        } else {
            if (!st_request(id, OP_READ, s, cnt, no_data, 0))
                return 0;
            for (i = 0; i < span; i++)
                wbuf[i] = rbuf[2 + i];
            for (i = 0; i < take; i++)
                wbuf[o + i] = src[i];
            data = wbuf;
        }
        if (!st_request(id, OP_WRITE, s, cnt, data, span))
            return 0;
        src += take;
        off += take;
        n -= take;
    }
    return st_request(id, OP_FLUSH, 0, 0, no_data, 0);     /* what was written is on the host's disk */
}

/* ---- looking at the mailbox, making disks ----------------------------------------------------- */

static int is_block(int c)
{
    return ch[c].state == S_READY && ((ch[c].type >> 24) & 255) == CLASS_BLOCK;
}

/* Wait (a few frames) for the emulator and the host to be seen. Quick when there is no mailbox at all. */
static void mb_settle(void)
{
    int *hd = (int *)MB_HEADER;
    int f, c, ready, seen = 0;

    mb_live = 0;
    if (!os->card_present())
        return;
    emu_beat = hd[9];
    emu_still = EMU_STILL;
    for (c = 0; c < MB_CHANNELS; c++) {
        ch[c].host_beat = host_part(c)[H_BEAT];
        ch[c].host_still = HOST_STILL;
    }
    if (hd[0] != MB_MAGIC)
        return;                              /* not formatted for v32dev: nothing to wait for */
    for (f = 0; f < 24; f++) {
        wait_frame();
        if (!mb_live) {
            if (f >= 6)
                break;                       /* no patched emulator: it would have shown by now */
            continue;
        }
        ready = 0;
        for (c = 0; c < MB_CHANNELS; c++)
            if (ch[c].state == S_READY)
                ready++;
        if (ready > 0)
            seen++;
        if (seen >= 3 || (ready == 0 && f >= 20))
            break;                           /* the host(s) that serve are in; or nobody does */
    }
}

/* the type a host announced, in words */
static void say_type(int type)
{
    int cl = (type >> 24) & 255;

    if (cl == 1)
        printf("block");
    else if (cl == 2)
        printf("char");
    else if (cl == 3)
        printf("pipe");
    else if (cl == 4)
        printf("socket");
    else
        printf("class %d", cl);
}

/* what a channel's disk is called: "DISK:" for one volume, "partitioned: DISK: DISK2:" for several */
static void say_volumes(int c)
{
    int devs[DOS_DISKS];
    int n, i;

    n = os->disk_volumes(ch[c].disk, devs);
    if (n < 2) {
        printf("%s", dfs_devname(ch[c].disk));
        return;
    }
    printf("partitioned:");
    for (i = 0; i < n; i++)
        printf(" %s", dfs_devname(devs[i]));
}

/* Make the DISK: of a channel, or bring the one it has up to date with what the host serves (a new image
 * of the same size is read again, another size gets the disk made again). Says what it did.
 * 1 if the channel has a disk afterwards. */
static int channel_update(int c)
{
    int dev, words;

    ch[c].changed = 0;
    if (ch[c].state != S_READY) {
        if (ch[c].disk >= 0) {               /* the host went away: the disk stays, its calls fail */
            printf("V32DEV: channel %d: no host (%s: not answering)\n", c, dfs_devname(ch[c].disk));
            return 1;
        }
        return 0;
    }
    if (!is_block(c)) {
        printf("V32DEV: channel %d: ", c);
        say_type(ch[c].type);
        printf(" device (not used by V32DOS)\n");
        return 0;
    }
    if ((ch[c].flags & FLAG_BYTES) != 0 || ch[c].sector_words < 1 || ch[c].sectors < 1) {
        printf("V32DEV: channel %d: a byte-mode file is not a V32DFS image (serve it without ,bytes)\n", c);
        return 0;
    }
    if (ch[c].max_sectors * ch[c].sector_words > MB_MSGMAX - 4)
        ch[c].max_sectors = (MB_MSGMAX - 4) / ch[c].sector_words;
    if (ch[c].max_sectors < 1) {
        printf("V32DEV: channel %d: a sector of %d words does not fit a message\n", c, ch[c].sector_words);
        return 0;
    }
    words = ch[c].sectors * ch[c].sector_words;
    if (ch[c].sectors > 0x7FFFFFFF / ch[c].sector_words)
        words = 0x7FFFFFFF;
    if (ch[c].disk >= 0) {
        if (words == ch[c].words) {          /* the same size: the host may have swapped the image */
            disks[c].readonly = (ch[c].flags & FLAG_RDONLY) != 0;
            dev = os->disk_remount(ch[c].disk);        /* (a new table makes the volumes again) */
            if (dev >= 0)
                ch[c].disk = dev;
            printf("V32DEV: channel %d is ", c);
            say_volumes(c);
            printf("\n");
            return 1;
        }
        if (!os->disk_remove(ch[c].disk)) {  /* another size: the old one has to go first */
            printf("V32DEV: channel %d changed size, but %s is busy: ", c, dfs_devname(ch[c].disk));
            os->print_error();
            ch[c].changed = 1;               /* try again at the next prompt */
            return 1;
        }
        ch[c].disk = -1;
    }
    disks[c].name = names[c];
    disks[c].words = words;
    disks[c].readonly = (ch[c].flags & FLAG_RDONLY) != 0;
    disks[c].id = c;
    disks[c].read = dsk_read;
    disks[c].write = dsk_write;
    dev = os->disk_register(&disks[c]);
    if (dev < 0) {
        printf("V32DEV: channel %d: ", c);
        os->print_error();
        return 0;
    }
    ch[c].disk = dev;
    ch[c].words = words;
    printf("V32DEV: channel %d is ", c);
    say_volumes(c);
    printf(" (%d words%s)\n", words, disks[c].readonly ? ", read-only" : "");
    return 1;
}

/* Look at the mailbox and make a DISK: of every word-mode block channel that has none yet (and bring
 * the one it already has up to date). Says what it finds. Returns the number of disks. */
static int v32dev_scan(void)
{
    int c, n = 0, served = 0;

    mb_settle();
    if (!os->card_present()) {
        printf("V32DEV: no memory card in MEM:\n");
        return 0;
    }
    if (!mb_live) {
        if (((int *)MB_HEADER)[0] != MB_MAGIC)
            printf("V32DEV: the card has no v32dev mailbox (v32dev.py format CARD)\n");
        else
            printf("V32DEV: the card has a mailbox, but this emulator does not keep it (the v32dev patch)\n");
        return 0;
    }
    for (c = 0; c < MB_CHANNELS; c++)
        if (ch[c].state == S_READY)
            served++;
    if (served == 0 && n == 0) {
        printf("V32DEV: the mailbox is there, but no host serves it (v32dev.py serve CARD --ch0 storage:FILE)\n");
    }
    for (c = 0; c < MB_CHANNELS; c++)
        n += channel_update(c);
    return n;
}

/* ---- the driver -------------------------------------------------------------------------------- */

static int v32dev_load(char *args)
{
    (void)args;
    v32dev_scan();
    return 1;                                /* loaded, with or without a host: V32DEV looks again */
}

static void v32dev_show(void)
{
    int c, n = 0;

    for (c = 0; c < MB_CHANNELS; c++)
        if (ch[c].disk >= 0)
            n++;
    printf("V32DEV.SYS is loaded: %d disk(s)\n", n);
}

/* Before each prompt: has the host come back or swapped an image under a DISK:? (Cheap: the mailbox is
 * looked at once a frame.) If so the disk is mounted again, and it says so. */
static void v32dev_poll(void)
{
    int c;

    mb_probe();
    for (c = 0; c < MB_CHANNELS; c++)
        if (ch[c].disk >= 0 && ch[c].changed && ch[c].state == S_READY)
            channel_update(c);
}

/* The V32DEV command: look again (a host started since, or swapped an image) and say what there is. */
static void v32dev_run(char *tail)
{
    (void)tail;
    v32dev_driver.loaded = 1;
    v32dev_scan();
}

void main(void)
{
    int c;

    for (c = 0; c < MB_CHANNELS; c++)
        ch[c].disk = -1;
    v32dev_driver.name = "V32DEV.SYS";
    v32dev_driver.command = "V32DEV";
    v32dev_driver.unit = "word";
    v32dev_driver.format = -1;               /* no V32DFS version of its own: never picked for a volume */
    v32dev_driver.per_word = 1;
    v32dev_driver.data_start = DFS_DATA_START;
    v32dev_driver.loaded = 0;
    v32dev_driver.load = v32dev_load;
    v32dev_driver.show = v32dev_show;
    v32dev_driver.run = v32dev_run;
    v32dev_driver.poll = v32dev_poll;
    dos_driver_register(&v32dev_driver);
}

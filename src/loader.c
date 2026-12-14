/* ****************************************************************************
 *  loader.c -- the module loader. Included by V32DOS.c after shell.c.
 *
 *  V32DOS can run code that is not in the cartridge's program: a DRIVER
 *  (C:\BYTEADDR.SYS, found by a DEVICE= line or by its command) or a PROGRAM
 *  (a .COM file that starts with the module magic, run like any command).
 *  Both are MODULES: files built by the host tool tools/v32mod from a C
 *  source (see mod/dosmod.h for how one is written, tools/v32mod.c for the
 *  file format and why it can be moved).
 *
 *  Why this works: the Vircon32 CPU runs code from RAM as readily as from
 *  the cartridge (the BIOS and v32io rely on it), and a module is built so
 *  that every word of it that is an address is on a list. Loading one is:
 *
 *    1. read the file's header; check it; malloc the image (code and the
 *       constants the compiler placed in it) and the data (the globals);
 *    2. read the image, then fix each listed code address by the distance
 *       between where the image was built to run (0x20000000, the
 *       cartridge) and where it is now, and each listed data address by the
 *       data block's address;
 *    3. call the module's global initializer (word 1 of the image is the
 *       address of the "call init" the compiler writes at the start), set
 *       the module's `os` (word 0 of its data) to the API table below, and
 *       call main (word 3 of the image).
 *
 *  A DRIVER's main registers its struct dos_driver and returns; the memory
 *  stays. A PROGRAM's main is the command; its memory is freed afterwards.
 *  A module runs on the caller's stack, in the same address space as V32DOS:
 *  it is trusted code, not a sandboxed one.
 *
 *  Since a module cannot name a V32DOS function, the table `mod_api` is
 *  everything it can reach (mod/dosapi.h). It is built at boot.
 * ****************************************************************************/

static struct dos_api mod_api;

/* ---- the API table ---------------------------------------------------------- */

static void api_puts(char *s)
{
    v32term_puts(s);
}

static void api_putc(int c)
{
    v32term_putc(c);
}

static void api_putd(int n)
{
    printf("%d", n);
}

static void *api_malloc(int words)
{
    return malloc(words);
}

static void api_free(void *p)
{
    free(p);
}

static int api_driver_register(struct dos_driver *d)
{
    int ok = dos_driver_register(d);

    if (ok)
        mod_last_driver = d;
    return ok;
}

static void api_flush(void)
{
    v32term_flush();
}

static void api_cls(void)
{
    cmd_cls();
}

static void api_get_time(int *tm)
{
    time_t t;
    struct tm *now;

    t = time(NULL);
    now = localtime(&t);
    tm[0] = now->tm_year + 1900;
    tm[1] = now->tm_mon + 1;
    tm[2] = now->tm_mday;
    tm[3] = now->tm_hour;
    tm[4] = now->tm_min;
    tm[5] = now->tm_sec;
}

static int api_ramdisk_words(int device)
{
    return dfs_is_ram(device) ? ram_words[device] : 0;
}

static int api_drive(void)
{
    return dos_drive;
}


static int api_card_present(void)
{
    return card_is_connected();
}

/* words of the whole card, whatever its volumes: for SYS, FDISK-like tools */
static void api_card_read(char *buf, int off, int n)
{
    if (off >= 0 && n > 0 && off + n <= CARD_WORDS && card_is_connected())
        card_read_data(buf, off, n);
}

static void api_card_write(char *buf, int off, int n)
{
    /* the BIOS's block at the end of the card is never ours to write */
    if (off >= 0 && n > 0 && off + n <= CARD_USABLE && card_is_connected())
        card_write_data(buf, off, n);
}

static int api_part_base(int device)
{
    return dfs_base[device];
}

static int api_part_span(int device)
{
    return dfs_span[device];
}

/* ---- version 5: keyboard, screen, clock ---------------------------------------- */

static int api_getkey(void)
{
    return dos_raw_key();
}

static int api_keyhit(void)
{
    return dos_poll_key();
}

/* Ctrl-C was pressed since the last call (or since the program started): 1, once */
static int api_breakhit(void)
{
    int r;

    dos_pollkeys();
    r = dos_break;
    dos_break = 0;
    return r;
}

/* version 15: the storage of a volume below any compression layer, and the host disks' layout */
static int api_media_read(int device, int *dst, int off, int n)
{
    if (!(dfs_is_card(device) || dfs_is_disk(device)) || off < 0 || n < 0 || off + n > dfs_span[device])
        return 0;
    return dfs_media_read(device, (char *)dst, off, n);
}

static int api_media_write(int device, int *src, int off, int n)
{
    if (!(dfs_is_card(device) || dfs_is_disk(device)) || off < 0 || n < 0 || off + n > dfs_span[device])
        return 0;
    return dfs_media_write(device, (char *)src, off, n);
}

static int api_disk_volumes(int device, int *devs)
{
    return dsk_volumes(device, devs);
}

static int api_disk_partition(int device, int count, int *size, int *mode)
{
    return dos_disk_partition(device, count, size, mode);
}

/* file data by the unit, through the driver and the layer (version 17) */
static int api_unit_read(int device, int *dst, int off, int n)
{
    if (!dfs_is_card(device) && !dfs_is_disk(device) && !dfs_is_ram(device))
        return 0;
    if (off < 0 || n < 0 || off + n > dfs_total(device))
        return 0;
    dfs_io_error = 0;
    dfs_read(device, (char *)dst, off, n);
    if (dfs_io_error) {                 /* a host disk that did not answer: zeros were read */
        dfs_io_error = 0;
        return 0;
    }
    return 1;
}

/* 0 also when a compressed volume could not take the data (the card is full) */
static int api_unit_write(int device, int *src, int off, int n)
{
    if (!dfs_is_card(device) && !dfs_is_disk(device) && !dfs_is_ram(device))
        return 0;
    if (off < 0 || n < 0 || off + n > dfs_total(device))
        return 0;
    dfs_io_error = 0;
    dfs_write(device, (char *)src, off, n);
    if (dfs_io_error) {
        dfs_io_error = 0;
        return 0;
    }
    return 1;
}

/* 1 stored, 0 not (a compressed volume whose card is full or not there) */
static int api_volume_sync(int device)
{
    dfs_io_error = 0;
    dfs_sync(device);
    if (dfs_io_error) {
        dfs_io_error = 0;
        return 0;
    }
    return 1;
}

static int api_hdd_sound(int on)
{
    int old = hdd_enabled;

    if (on >= 0)
        hdd_enabled = on ? 1 : 0;
    return old;
}

/* version 19: run a command line as if it had been typed, from inside a program (CC runs ASM this way).
 * Returns the errorlevel the command left (0 success); 1, with nothing run, for a line of DOS_LINE_MAX
 * characters or more. The caller's argument tail, errorlevel, Ctrl-C flag and pump hook are put back
 * afterwards (a program the line starts clears the last two when it is loaded and when it ends). */
static int api_exec(char *line)
{
    char buf[DOS_LINE_MAX];
    char *saved_args = mod_api.args;
    dos_hook saved_pump = dos_pump;
    int saved_level = dos_errorlevel, saved_break = dos_break, r;

    if (slen(line) >= DOS_LINE_MAX)
        return 1;
    scopy(buf, line);
    dos_errorlevel = 0;
    execute_line(buf);
    r = dos_errorlevel;
    dos_errorlevel = saved_level;
    dos_break = saved_break;
    dos_pump = saved_pump;
    mod_api.args = saved_args;
    return r;
}

static int api_disk_read(int device, int *dst, int off, int n)
{
    return dos_disk_raw(device, dst, off, n, 0);
}

static int api_disk_write(int device, int *src, int off, int n)
{
    return dos_disk_raw(device, src, off, n, 1);
}

static int api_disk_layout(int device, int *bs, int *bootsz, int *total)
{
    return dos_disk_layout(device, bs, bootsz, total);
}

static int api_stdin_redirected(void)
{
    return dos_in_h >= 0 || dos_in_eof;
}

static int api_output_is_screen(void)
{
    return dos_out_h == -1;
}

static int api_getkey_tty(void)
{
    int saved = dos_in_h, c;

    dos_in_h = -1;
    c = dos_raw_key();
    dos_in_h = saved;
    return c;
}

static int api_getline(char *buf, int max)
{
    return dos_read_line(buf, max);
}

/* the games' calls (src/game.c, included after the line editor) */
static int api_gfx_begin(void);
static void api_gfx_end(void);
static void api_gfx_clear(int color);
static void api_gfx_rect(int x, int y, int w, int h, int color);
static void api_gfx_text(int x, int y, char *s, int color, int scale);
static int api_pad(int port);
static int api_pad_frames(int port, int button);
static void api_sound(int channel, int hz, int frames);
static int api_rnd(int n);
static void game_program_done(void);
static void game_pump(void);

static void api_frame(void)
{
    v32term_frame();
    game_pump();
}

static int api_ticks(void)
{
    return kbd_frame_counter();
}

static void api_term_goto(int row, int col)
{
    v32term_goto(row, col);
}

static void api_term_attr(int attr)
{
    dos_term_attr = attr;
    v32term_attr(attr);
}

static void api_term_set(int row, int col, int cell)
{
    if (row >= 0 && row < V32TERM_ROWS && col >= 0 && col < V32TERM_COLS)
        v32term_set(row, col, cell);
}

static int api_term_get(int row, int col)
{
    if (row < 0 || row >= V32TERM_ROWS || col < 0 || col >= V32TERM_COLS)
        return 0;
    return v32term_get(row, col);
}

static void api_term_text(int row, int col, char *s, int attr)
{
    if (row >= 0 && row < V32TERM_ROWS && col >= 0 && col < V32TERM_COLS)
        v32term_text(row, col, s, attr);
}

static void api_term_fill(int row, int col, int h, int w, int cell)
{
    if (row < 0 || col < 0 || h < 1 || w < 1)
        return;
    if (row + h > V32TERM_ROWS)
        h = V32TERM_ROWS - row;
    if (col + w > V32TERM_COLS)
        w = V32TERM_COLS - col;
    if (h > 0 && w > 0)
        v32term_fill(row, col, h, w, cell);
}

static int api_exists(char *path)
{
    return sh_exists(path);
}

/* the libc allocator's statistics (v32cc's <stdlib.h>: v32_heap_info); the figures are in words */
static void api_heap_info(int *start, int *end, int *used, int *freew, int *largest)
{
    v32_heap_info(start, end, used, freew, largest);
}

/* ---- version 8: for SETUP ---- */

static int api_partition(int count, int *size, int *mode)
{
    int i, ok;

    ok = card_partition(count, size, mode);
    for (i = 0; i < DOS_VOLUMES; i++)
        dos_cwd[DOS_VOL_DEV(i)][0] = '\0';
    if (dfs_is_card(dos_drive) && dfs_state[dos_drive] == DOS_ST_ABSENT)
        dos_drive = DOS_DEV_MEM;
    return ok;
}

static int api_format(int device, int mode, int space)
{
    if (dfs_state[device] == DOS_ST_ABSENT) {
        dos_errno = DOS_ERR_ABSENT;
        return 0;
    }
    if (device == DOS_DEV_CART || device == DOS_DEV_BIOS) {
        dos_errno = DOS_ERR_RDONLY;
        return 0;
    }
    dfs_format_mode = mode;
    dfs_format_space = space;
    dfs_format(device);
    dfs_format_mode = -1;
    dfs_format_space = -1;
    dos_cwd[device][0] = '\0';
    return dfs_state[device] == DOS_ST_READY;
}

static int api_device_line(char *value)
{
    char defdev[DOS_LINE_MAX];

    defdev[0] = '\0';
    return cfg_device(value, defdev);
}

static int api_boot_device(void)
{
    return dos_boot_dev;
}

static int api_in_bios(void)
{
    return dos_in_bios();
}

static void api_set_errorlevel(int n)
{
    dos_errorlevel = n;
}

static int api_term_color(int ink)
{
    return v32term_palette[ink & 15];
}

static int api_term_paper(int color)
{
    int old = v32term_paper;

    if (color != -1 && color != old) {
        v32term_paper = color;
        v32term_redraw();
    }
    return old;
}

/* ---- version 10: for the commands that used to be built in ---- */

#define DOS_TONE_LOOP_END 1280          /* the end of tone.wav's loop (a whole number of cycles) */

static int api_driver_serving(int device, int what)
{
    struct dos_driver *d;

    if (what == 2)
        return dfs_layer[device] != 0;
    if (what == 1) {
        d = dos_driver_for_format(DFS_VERSION_SPACE);
        return d != 0 && d->loaded && d->serves != 0 && d->serves(device);
    }
    return dos_driver_serving(device) != 0;
}

static int api_last_error(void)
{
    return dos_errno;
}

static int api_fsize(int h)
{
    return dos_files[h].size;
}

static void api_show_devices(void)
{
    fdisk_show_all();
}

static int api_kbd_port(int port)
{
    if (port >= 0 && port <= 3)
        kbd_reset(port);
    return kbd_port;
}

static int api_kbd_connected(void)
{
    return kbd_connected();
}

static void api_kbd_poll(void)
{
    if (kbd_connected())
        kbd_update();
}

static void api_set_pump(dos_hook fn)
{
    dos_pump = fn;
}

static int api_term_ink(int ink, int color)
{
    int old = v32term_palette[ink & 15];

    if (color != -1)
        v32term_palette[ink & 15] = color;
    return old;
}

static int api_term_paper_set(int color)
{
    int old = v32term_paper;

    if (color != -1)
        v32term_paper = color;
    return old;
}

static void api_term_redraw(void)
{
    v32term_redraw();
}

/* every cell empty, and drawn as such: nothing to repaint over a picture */
static void api_term_text_blank(void)
{
    int i;

    for (i = 0; i < V32TERM_CELLS; i++) {
        v32term_want[i] = ' ';
        v32term_shown[i] = ' ';
    }
    v32term_dirty = 0;
    v32term_goto(0, 0);
}

/* the picture was redrawn under the text: show every cell with a character in it again */
static void api_term_text_repaint(void)
{
    int i;

    for (i = 0; i < V32TERM_CELLS; i++)
        if ((v32term_want[i] & V32TERM_CHAR) != ' ')
            v32term_shown[i] = -1;
    v32term_dirty_all();
}

static int api_tone_sound(int *loop_start, int *loop_end)
{
    if (dos_in_bios() && bios_tone_end > 0) {   /* run from the BIOS, maybe with no cartridge */
        *loop_start = bios_tone_start;
        *loop_end = bios_tone_end;
        return -1;
    }
    *loop_start = 0;
    *loop_end = DOS_TONE_LOOP_END;
    return SND_TONE;
}

static void mod_api_init(void)
{
    mod_api.version = DOSAPI_VERSION;
    mod_api.args = "";
    mod_api.puts = api_puts;
    mod_api.putc = api_putc;
    mod_api.putd = api_putd;
    mod_api.malloc = api_malloc;
    mod_api.free = api_free;
    mod_api.upch = upch;
    mod_api.streq = streq;
    mod_api.slen = slen;
    mod_api.scopy = scopy;
    mod_api.sappend = sappend;
    mod_api.dfs_wread = dfs_wread;
    mod_api.dfs_wwrite = dfs_wwrite;
    mod_api.dfs_devname = dfs_devname;
    mod_api.dfs_unit = dfs_unit;
    mod_api.dfs_driver_changed = dfs_driver_changed;
    mod_api.dos_dev_by_name = dos_dev_by_name;
    mod_api.state = dfs_state;
    mod_api.locked = dfs_locked;
    mod_api.ramdisk_create = dos_ramdisk_create;
    mod_api.ramdisk_remove = dos_ramdisk_remove;
    mod_api.ramdisk_words = api_ramdisk_words;
    mod_api.is_ram = dfs_is_ram;
    mod_api.driver_register = api_driver_register;
    mod_api.driver_load = dos_driver_load;
    mod_api.fopen = dos_fopen;
    mod_api.fgetc = dos_fgetc;
    mod_api.fputc = dos_fputc;
    mod_api.fclose = dos_fclose;
    mod_api.print_error = dos_print_error;
    mod_api.flush = api_flush;
    mod_api.dos_version = DOS_VERSION;
    mod_api.cls = api_cls;
    mod_api.get_time = api_get_time;
    mod_api.mkdir = dos_mkdir;
    mod_api.rmdir = dos_rmdir;
    mod_api.rename = dos_rename;
    mod_api.drive = api_drive;
    mod_api.drive_usable = dos_drive_usable;
    mod_api.free_units = dfs_free_words;
    mod_api.total_units = dfs_total;
    mod_api.data_start = dfs_dstart;
    mod_api.comma_num = comma_num;
    mod_api.parse_path = dos_parse_path;
    mod_api.find = dfs_find;
    mod_api.volume = dfs_volume;
    mod_api.path_last = path_last;
    mod_api.path_list_child = path_list_child;
    mod_api.wild_match = wild_match;
    mod_api.split_wild = dos_split_wild;
    mod_api.ljust = ljust;
    mod_api.rjust = rjust;
    mod_api.writable = dfs_writable;
    mod_api.write_dir = dfs_write_dir;
    mod_api.delete = dos_delete;
    mod_api.dirs = dfs_dir;
    mod_api.card_present = api_card_present;
    mod_api.card_read = api_card_read;
    mod_api.card_write = api_card_write;
    mod_api.part_base = api_part_base;
    mod_api.part_span = api_part_span;
    mod_api.remount = dfs_mount_card;
    mod_api.getkey = api_getkey;
    mod_api.keyhit = api_keyhit;
    mod_api.getline = api_getline;
    mod_api.frame = api_frame;
    mod_api.ticks = api_ticks;
    mod_api.term_goto = api_term_goto;
    mod_api.term_attr = api_term_attr;
    mod_api.term_set = api_term_set;
    mod_api.term_get = api_term_get;
    mod_api.term_text = api_term_text;
    mod_api.term_fill = api_term_fill;
    mod_api.exists = api_exists;
    mod_api.heap_info = api_heap_info;
    mod_api.partition = api_partition;
    mod_api.format = api_format;
    mod_api.device_line = api_device_line;
    mod_api.boot_device = api_boot_device;
    mod_api.in_bios = api_in_bios;
    mod_api.set_errorlevel = api_set_errorlevel;
    mod_api.term_color = api_term_color;
    mod_api.term_paper = api_term_paper;
    mod_api.driver_serving = api_driver_serving;
    mod_api.last_error = api_last_error;
    mod_api.fsize = api_fsize;
    mod_api.show_devices = api_show_devices;
    mod_api.kbd_port = api_kbd_port;
    mod_api.kbd_connected = api_kbd_connected;
    mod_api.kbd_poll = api_kbd_poll;
    mod_api.set_pump = api_set_pump;
    mod_api.term_ink = api_term_ink;
    mod_api.term_paper_set = api_term_paper_set;
    mod_api.term_redraw = api_term_redraw;
    mod_api.term_text_blank = api_term_text_blank;
    mod_api.term_text_repaint = api_term_text_repaint;
    mod_api.tone_sound = api_tone_sound;
    mod_api.disk_register = dos_disk_register;
    mod_api.disk_remove = dos_disk_remove;
    mod_api.disk_device = dos_disk_device;
    mod_api.disk_remount = dos_disk_remount;
    mod_api.stdin_redirected = api_stdin_redirected;
    mod_api.output_is_screen = api_output_is_screen;
    mod_api.getkey_tty = api_getkey_tty;
    mod_api.breakhit = api_breakhit;
    mod_api.media_read = api_media_read;
    mod_api.media_write = api_media_write;
    mod_api.disk_volumes = api_disk_volumes;
    mod_api.disk_partition = api_disk_partition;
    mod_api.disk_layout = api_disk_layout;
    mod_api.disk_read = api_disk_read;
    mod_api.disk_write = api_disk_write;
    mod_api.unit_read = api_unit_read;
    mod_api.unit_write = api_unit_write;
    mod_api.volume_sync = api_volume_sync;
    mod_api.hdd_sound = api_hdd_sound;
    mod_api.exec = api_exec;
    mod_api.gfx_begin = api_gfx_begin;
    mod_api.gfx_end = api_gfx_end;
    mod_api.gfx_clear = api_gfx_clear;
    mod_api.gfx_rect = api_gfx_rect;
    mod_api.gfx_text = api_gfx_text;
    mod_api.pad = api_pad;
    mod_api.pad_frames = api_pad_frames;
    mod_api.sound = api_sound;
    mod_api.rnd = api_rnd;
}

/* ---- reading a module file ---------------------------------------------------- */

/* the next 32-bit word of the file (4 bytes, low first); -1 in *bad at the end.
 * A file is in memory whole, one byte per word (src/fs.c), so the bytes are
 * taken straight from its buffer rather than through four dos_fgetc calls:
 * reading a module was a fifth of a BASIC run before. */
static int mod_rdword(int h, int *bad)
{
    struct dos_file *f = &dos_files[h];
    int *d, w;

    if (!f->used || f->writing || f->pos + 4 > f->size) {
        *bad = 1;
        return 0;
    }
    d = f->data + f->pos;
    f->pos += 4;
    w = d[0] & 255;
    w |= (d[1] & 255) << 8;
    w |= (d[2] & 255) << 16;
    w |= (d[3] & 255) << 24;
    return w;
}

/* n words of the file into dst, and their sum (wrapping). A short file sets
 * *bad and leaves the rest of dst as it was. */
static int mod_rdblock(int h, int *dst, int n, int *bad)
{
    struct dos_file *f = &dos_files[h];
    int *d, i, w, sum = 0;

    if (!f->used || f->writing || f->pos + 4 * n > f->size) {
        *bad = 1;
        return 0;
    }
    d = f->data + f->pos;
    f->pos += 4 * n;
    for (i = 0; i < n; i++) {
        w = d[0] & 255;
        w |= (d[1] & 255) << 8;
        w |= (d[2] & 255) << 16;
        w |= (d[3] & 255) << 24;
        d += 4;
        dst[i] = w;
        sum += w;
    }
    return sum;
}

/* Is the file a module (does it begin with the magic)? */
static int mod_is_module(char *path)
{
    int h, bad = 0, w;

    h = dos_fopen(path, 0);
    if (h < 0)
        return 0;
    w = mod_rdword(h, &bad);
    dos_fclose(h);
    return !bad && w == MOD_MAGIC;
}

/* Read, fix and start a module. `kind` is what the caller needs (a driver
 * or a program); `tail` is a program's command tail. On success a driver
 * stays and 1 is returned; a program has run and is gone. 0 with a message
 * when it fails. */
static int mod_run(char *path, int kind, char *tail)
{
    int h, bad = 0, i, w, sum, delta;
    int version, filekind, nimage, ndata, ncode, ndatar, checksum, paper;
    int *code, *data;
    void (*fn)(void);

    dos_break = 0;                          /* a Ctrl-C from before is not this program's */
    h = dos_fopen(path, 0);
    if (h < 0) {
        dos_print_error();
        return 0;
    }
    w = mod_rdword(h, &bad);
    if (bad || w != MOD_MAGIC) {
        dos_fclose(h);
        printf("%s is not a module file\n", path);
        return 0;
    }
    version = mod_rdword(h, &bad);
    filekind = mod_rdword(h, &bad);
    w = mod_rdword(h, &bad);                    /* the API version it wants */
    nimage = mod_rdword(h, &bad);
    ndata = mod_rdword(h, &bad);
    ncode = mod_rdword(h, &bad);
    ndatar = mod_rdword(h, &bad);
    checksum = mod_rdword(h, &bad);
    if (bad || version != MOD_FORMAT || nimage < 5 || nimage > MOD_MAX_WORDS ||
        ndata < 1 || ndata > MOD_MAX_WORDS || ncode < 0 || ncode > nimage ||
        ndatar < 0 || ndatar > nimage) {
        dos_fclose(h);
        printf("%s: bad module header\n", path);
        return 0;
    }
    if (w < DOSAPI_MIN_VERSION) {
        dos_fclose(h);
        printf("%s was built for an older V32DOS: rebuild it\n", path);
        return 0;
    }
    if (w > DOSAPI_VERSION) {
        dos_fclose(h);
        printf("%s needs a newer V32DOS (module API %d)\n", path, w);
        return 0;
    }
    if (filekind != kind) {
        dos_fclose(h);
        if (kind == MOD_KIND_DRIVER)
            printf("%s is a program, not a driver\n", path);
        else
            printf("%s is a driver, not a program (use DEVICE=)\n", path);
        return 0;
    }
    code = (int *)malloc(nimage);
    data = (int *)malloc(ndata);
    if (code == NULL || data == NULL) {
        if (code != NULL)
            free(code);
        if (data != NULL)
            free(data);
        dos_fclose(h);
        printf("Not enough memory to load %s\n", path);
        return 0;
    }
    sum = mod_rdblock(h, code, nimage, &bad);
    for (i = 0; i < ndata; i++)
        data[i] = 0;
    /* the address lists: fixed as they come, the checksum covers them too */
    delta = (int)code - 0x20000000;
    for (i = 0; i < ncode && !bad; i++) {
        w = mod_rdword(h, &bad);
        sum += w;
        if (w < 0 || w >= nimage)
            bad = 1;
        else
            code[w] += delta;
    }
    for (i = 0; i < ndatar && !bad; i++) {
        w = mod_rdword(h, &bad);
        sum += w;
        if (w < 0 || w >= nimage)
            bad = 1;
        else
            code[w] += (int)data;
    }
    dos_fclose(h);
    if (bad || sum != checksum) {
        free(code);
        free(data);
        printf("%s: damaged module file\n", path);
        return 0;
    }

    mod_api.args = tail;
    mod_last_driver = 0;
    kbd_update();                       /* the key that started it (Enter) is down: not a fresh press for the program */
    kbd_down_stale();
    paper = v32term_paper;
    fn = (void (*)(void))code[1];       /* the global initializer */
    fn();
    data[0] = (int)&mod_api;            /* `os` */
    fn = (void (*)(void))code[3];       /* main */
    fn();
    mod_api.args = "";
    dos_pump = 0;                       /* a program that forgot its pump hook */
    if (kind == MOD_KIND_PROGRAM)
        game_program_done();            /* a game that forgot gfx_end, its tones still sounding */
    if (v32term_paper != paper) {       /* a program that changed the paper puts it back */
        v32term_paper = paper;
        v32term_redraw();
    }
    if (kind == MOD_KIND_PROGRAM) {
        free(code);
        free(data);
        return 1;
    }
    if (mod_last_driver == 0) {         /* a driver that registered nothing */
        free(code);
        free(data);
        printf("%s did not register a driver\n", path);
        return 0;
    }
    return 1;
}

/* ---- the commands and the drivers that use it ----------------------------------- */

/* Run a program module (a command file that begins with the magic). */
static void mod_run_program(char *path, char *tail)
{
    mod_run(path, MOD_KIND_PROGRAM, tail);
}

/* Where is the driver file `name`? A name with a path or a device is taken
 * as it is; a bare name is looked for in the root of the boot device (when
 * it can be read), then C:\ and C:\DOS. 1 and `found` if there is a file. */
static int mod_find_driver(char *name, char *found)
{
    int i, qualified = 0;

    for (i = 0; name[i] != '\0'; i++)
        if (name[i] == '\\' || name[i] == '/' || name[i] == ':')
            qualified = 1;
    if (qualified) {
        scopy(found, name);
        if (sh_exists(found))
            return 1;
        return 0;
    }
    if (dfs_state[dos_boot_dev] == DOS_ST_READY) {
        scopy(found, dfs_devname(dos_boot_dev));
        sappend(found, "\\");
        sappend(found, name);
        if (sh_exists(found))
            return 1;
    }
    scopy(found, "C:\\");
    sappend(found, name);
    if (sh_exists(found))
        return 1;
    scopy(found, "C:\\DOS\\");
    sappend(found, name);
    if (sh_exists(found))
        return 1;
    if (dos_in_bios() && dfs_state[DOS_DEV_BIOS] == DOS_ST_READY) {   /* the ROM disk (B:) */
        scopy(found, "B:\\");
        sappend(found, name);
        if (sh_exists(found))
            return 1;
        scopy(found, "B:\\DOS\\");
        sappend(found, name);
        return sh_exists(found);
    }
    return 0;
}

/* Load a driver module: `name` is a file name (with or without a path). The
 * driver registers itself and is left in mod_last_driver. 1 on success. */
static int mod_load_driver(char *name)
{
    char path[DOS_MAX_PATH + 16];

    if (!mod_find_driver(name, path)) {
        printf("Bad or missing driver: %s\n", name);
        return 0;
    }
    return mod_run(path, MOD_KIND_DRIVER, "");
}

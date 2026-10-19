/* ****************************************************************************
 *  bya_read.h -- the READ side of byte addressing (V32DFS version 2): how
 *  bytes are packed four to a word, and how the packed directory is read.
 *
 *  Included by BOTH sides, as one source text:
 *    - V32DOS itself (src/driver.c), where it is the "boot reader" of the
 *      placeholder BYTEADDR.SYS entry: enough to mount a byte-addressed
 *      card and fetch CONFIG.SYS from it before any driver is loaded (the
 *      CONFIG.SYS that names the driver may be on the very card it unlocks);
 *    - mod/byteaddr.c, the real BYTEADDR.SYS module.
 *  dfs_wread and dfs_dir are the system's own in one and the module's macros
 *  for os->... in the other (mod/dosmod.h); the code cannot tell.
 * ****************************************************************************/

#define BYA_CHUNK 128                   /* words moved at a time */

static int bya_wbuf[BYA_CHUNK + 1];     /* a chunk of raw words; +1 is a guard */

/* ---- bytes <-> words ------------------------------------------------------- */

/* n bytes starting at byte offset boff of the device -> dst, one byte
 * (0-255) per word */
static void bya_read(int device, int *dst, int boff, int n)
{
    int k, take, nw, i, sh, wi, word;

    while (n > 0) {
        k = boff & 3;                   /* first byte, within its word */
        take = BYA_CHUNK * 4 - k;
        if (take > n)
            take = n;
        nw = (k + take + 3) >> 2;       /* words to fetch */
        dfs_wread(device, (char *)bya_wbuf, boff >> 2, nw);
        sh = k << 3;
        wi = 0;
        word = bya_wbuf[0];
        for (i = 0; i < take; i++) {
            dst[i] = (word >> sh) & 255;
            sh += 8;
            if (sh == 32) {
                sh = 0;
                wi++;
                word = bya_wbuf[wi];
            }
        }
        dst += take;
        boff += take;
        n -= take;
    }
}

/* ---- the packed directory ---------------------------------------------------- */

/* dfs_dir[device] <- the device's directory */
static void bya_read_dir(int device)
{
    int buf[DFS_BENTRY_WORDS];
    struct dfs_entry *e;
    int i, j, k, w;

    for (i = 0; i < DFS_ENTRIES; i++) {
        dfs_wread(device, (char *)buf, DFS_DIR_START + i * DFS_BENTRY_WORDS,
                  DFS_BENTRY_WORDS);
        e = &dfs_dir[device][i];
        for (j = 0; j < 16; j++) {
            w = buf[j];
            for (k = 0; k < 4; k++)
                if (j * 4 + k < DOS_MAX_PATH)
                    e->path[j * 4 + k] = (w >> (k << 3)) & 255;
        }
        e->path[DOS_MAX_PATH - 1] = '\0';
        e->start = buf[16];
        e->size = buf[17];
    }
}

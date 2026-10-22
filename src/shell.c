/* ****************************************************************************
 *  shell.c -- COMMAND.COM, the V32DOS command interpreter. Included by
 *  v32dos.c after cmds.c (and edit.c, basic.c...), whose cmd_* functions it
 *  registers as the built-in commands.
 *
 *  What a line typed at the prompt does:
 *
 *   1. An INTERNAL command runs: CD, PATH, EXIT, "?" and a bare device name.
 *      They change the shell's own state and have no file.
 *   2. Otherwise the word is looked up as a FILE: NAME.COM, then NAME.BAT,
 *      in the current directory and then every directory of PATH (and last
 *      of all C:\DOS, so that a PATH set to nothing cannot lose every
 *      command). A word with a path or a drive is looked for only there, and
 *      one with an extension is looked for only as written.
 *   3. A .BAT file runs line by line. A .COM file starts with a line
 *      "V32COM <kind> ...": BUILTIN <name> runs the built-in command <name>
 *      (the commands of C:\DOS are all stubs of this kind, cmdtab.c); DRIVER
 *      <file> runs the command of a driver module, loading its file first if
 *      need be (BYTEADDR.COM); SHELL marks COMMAND.COM itself. A .COM file
 *      that does not begin with that line but with the module magic is a
 *      PROGRAM: code, loaded and run by the loader (loader.c).
 *
 *  At boot the shell is itself a file. CONFIG.SYS may say SHELL=<file>;
 *  without it COMMAND.COM in the root of the boot device is used, and
 *  failing that C:\COMMAND.COM. The file is checked for its V32COM SHELL
 *  line before the shell starts (sh_load_shell). Should it be unusable the
 *  built-in commands are called directly, so a broken card never leaves
 *  the prompt without commands.
 * ****************************************************************************/

#define SH_MAX_BUILTINS 24
#define SH_BATCH_DEPTH  4

struct sh_builtin {
    char *name;
    void (*run)(char *tail);
};

static struct sh_builtin sh_builtins[SH_MAX_BUILTINS];
static int sh_builtin_count = 0;
static char dos_path[DOS_LINE_MAX];     /* PATH: directories, separated by ; */
static int sh_batch_depth = 0;
static int sh_have_shell = 0;           /* a COMMAND.COM was found at boot */
static char *sh_exts[2] = { ".COM", ".BAT" };

/* the loader (loader.c) */
static int mod_is_module(char *path);
static void mod_run_program(char *path, char *tail);
static int mod_load_driver(char *name);
static void bi_byteaddr(char *tail);

/* ---- the built-in commands ---------------------------------------------- */

/* the commands that take no argument, adapted to the common form */
static void bi_help(char *tail) { cmd_help(); }
static void bi_cls(char *tail) { cmd_cls(); }
static void bi_free(char *tail) { cmd_free(); }
static void bi_fdisk(char *tail) { cmd_fdisk(); }
static void bi_date(char *tail) { cmd_date(); }
static void bi_time(char *tail) { cmd_time(); }
static void bi_ver(char *tail) { cmd_ver(); }

static void sh_add(char *name, void (*run)(char *tail))
{
    if (sh_builtin_count >= SH_MAX_BUILTINS)
        return;
    sh_builtins[sh_builtin_count].name = name;
    sh_builtins[sh_builtin_count].run = run;
    sh_builtin_count++;
}

/* Boot: the commands built into the cartridge, and the default PATH. */
static void sh_register(void)
{
    sh_builtin_count = 0;
    sh_add("HELP", bi_help);
    sh_add("CLS", bi_cls);
    sh_add("DIR", cmd_dir);
    sh_add("MD", cmd_md);
    sh_add("RD", cmd_rd);
    sh_add("TYPE", cmd_type);
    sh_add("COPY", cmd_copy);
    sh_add("DEL", cmd_del);
    sh_add("REN", cmd_ren);
    sh_add("EDIT", cmd_edit);
    sh_add("FREE", bi_free);
    sh_add("FORMAT", cmd_format);
    sh_add("FDISK", bi_fdisk);
    sh_add("DATE", bi_date);
    sh_add("TIME", bi_time);
    sh_add("ECHO", cmd_echo);
    sh_add("KBD", cmd_kbd);
    sh_add("VER", bi_ver);
    sh_add("BASIC", cmd_basic);
    sh_add("BYTEADDR", bi_byteaddr);
    scopy(dos_path, "M:\\DOS;C:\\DOS");
    dos_shell_path[0] = '\0';
}

/* Run the built-in command of that name (or a driver's command). 1 if
 * there is one. */
static int sh_run_builtin(char *name, char *tail)
{
    int i;

    for (i = 0; i < sh_builtin_count; i++)
        if (streq(name, sh_builtins[i].name)) {
            sh_builtins[i].run(tail);
            return 1;
        }
    return dos_driver_command(name, tail);
}

/* ---- batch files --------------------------------------------------------- */

static void execute_line(char *line);

/* Run a .BAT file, its lines echoed and executed as if typed. */
static void run_batch(char *path)
{
    char line[DOS_LINE_MAX];
    int h, c, i = 0;

    if (sh_batch_depth >= SH_BATCH_DEPTH) {
        printf("Batch files nested too deeply\n");
        return;
    }
    h = dos_fopen(path, 0);
    if (h < 0) {
        dos_print_error();
        return;
    }
    sh_batch_depth++;
    for (;;) {
        c = dos_fgetc(h);
        if (c < 0) {
            line[i] = '\0';
            if (i > 0) {
                v32term_puts(line);
                v32term_putc('\n');
                v32term_flush();
                execute_line(line);
            }
            break;
        }
        c &= 255;
        if (c == 13)
            continue;
        if (c == 10) {
            line[i] = '\0';
            if (i > 0) {
                v32term_puts(line);
                v32term_putc('\n');
                v32term_flush();
                execute_line(line);
            }
            i = 0;
        } else if (i < DOS_LINE_MAX - 1) {
            line[i] = c;
            i++;
        }
    }
    sh_batch_depth--;
    dos_fclose(h);
}

/* ---- finding a command file ----------------------------------------------- */

/* is there a file of that name (not a directory) on a mounted device? Quiet:
 * no error is printed, and the file is not opened. */
static int sh_exists(char *name)
{
    char p[DOS_MAX_PATH];
    int device, idx;

    if (!dos_parse_path(p, &device, name))
        return 0;
    if (dfs_state[device] != DOS_ST_READY)
        return 0;
    idx = dfs_find(device, p);
    return idx >= 0 && dfs_dir[device][idx].size >= 0;
}

/* dir (dlen characters of it) + a backslash if it needs one + name + ext
 * into out. 0 when that would be too long for a path. */
static int sh_join(char *out, char *dir, int dlen, char *name, char *ext)
{
    int n, i;

    if (dlen + slen(name) + slen(ext) + 2 > DOS_MAX_PATH + 8)
        return 0;
    for (i = 0; i < dlen; i++)
        out[i] = dir[i];
    n = dlen;
    if (n > 0 && out[n - 1] != '\\' && out[n - 1] != ':') {
        out[n] = '\\';
        n++;
    }
    out[n] = '\0';
    sappend(out, name);
    sappend(out, ext);
    return 1;
}

/* try name + each extension in one directory. 1 and `found` if one exists */
static int sh_try_dir(char *found, char *dir, int dlen, char *name, int hasdot)
{
    int e;

    for (e = 0; e < 2; e++) {
        if (hasdot) {
            if (e > 0)
                return 0;
            if (!sh_join(found, dir, dlen, name, ""))
                return 0;
        } else if (!sh_join(found, dir, dlen, name, sh_exts[e]))
            continue;
        if (sh_exists(found))
            return 1;
    }
    return 0;
}

/* Where is the command file `cmd`? `found` (DOS_MAX_PATH + 16) gets its path. */
static int sh_find(char *cmd, char *found)
{
    int i, sep = -1, hasdot = 0, qualified = 0, n, a, b;

    for (i = 0; cmd[i] != '\0'; i++)
        if (cmd[i] == '\\' || cmd[i] == '/' || cmd[i] == ':') {
            qualified = 1;
            sep = i;
        }
    for (i = sep + 1; cmd[i] != '\0'; i++)
        if (cmd[i] == '.')
            hasdot = 1;
    n = slen(cmd);
    if (hasdot && !(n > 4 && (streq(cmd + n - 4, ".COM") ||
                              streq(cmd + n - 4, ".BAT"))))
        return 0;                       /* an extension that is not runnable */
    if (sh_try_dir(found, "", 0, cmd, hasdot))
        return 1;                       /* the current directory */
    if (qualified)
        return 0;
    a = 0;
    while (dos_path[a] != '\0') {        /* PATH, entry by entry */
        b = a;
        while (dos_path[b] != '\0' && dos_path[b] != ';')
            b++;
        if (b > a && sh_try_dir(found, dos_path + a, b - a, cmd, hasdot))
            return 1;
        a = b;
        if (dos_path[a] == ';')
            a++;
    }
    return sh_try_dir(found, "C:\\DOS", 6, cmd, hasdot);
}

/* ---- running a command file ------------------------------------------------ */

/* the first line of a file, up to max - 1 characters. 0 if it won't open */
static int sh_read_line(char *path, char *line, int max)
{
    int h, c, i = 0;

    h = dos_fopen(path, 0);
    if (h < 0)
        return 0;
    for (;;) {
        c = dos_fgetc(h);
        if (c < 0)
            break;
        c &= 255;
        if (c == '\n' || c == '\r')
            break;
        if (i < max - 1) {
            line[i] = c;
            i++;
        }
    }
    line[i] = '\0';
    dos_fclose(h);
    return 1;
}

/* the next blank-separated word of line, from *pos, into word */
static void sh_word(char *line, int *pos, char *word, int max)
{
    int i = *pos, j = 0;

    while (line[i] == ' ' || line[i] == '\t')
        i++;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t') {
        if (j < max - 1) {
            word[j] = upch(line[i]);
            j++;
        }
        i++;
    }
    word[j] = '\0';
    *pos = i;
}

/* A command that belongs to a driver file: run `tail` as the driver's
 * command, loading the driver's file first if it is not in memory yet. */
static void sh_run_driver(char *name, char *tail)
{
    struct dos_driver *d = dos_driver_find(name);

    if (d == 0 || !d->present) {
        if (!mod_load_driver(name))
            return;
        d = dos_driver_find(name);
    }
    if (d == 0 || d->run == 0) {
        printf("%s has no command\n", name);
        return;
    }
    d->run(tail);
}

static void bi_byteaddr(char *tail)
{
    sh_run_driver("BYTEADDR.SYS", tail);
}

/* Run a command file found by sh_find. */
static void sh_exec_file(char *path, char *tail)
{
    char line[DOS_LINE_MAX];
    char magic[16];
    char kind[16];
    char name[32];
    int p = 0, n;

    n = slen(path);
    if (n > 4 && streq(path + n - 4, ".BAT")) {
        run_batch(path);
        return;
    }
    if (mod_is_module(path)) {          /* a program: code, not a stub */
        mod_run_program(path, tail);
        return;
    }
    if (!sh_read_line(path, line, DOS_LINE_MAX)) {
        dos_print_error();
        return;
    }
    sh_word(line, &p, magic, 16);
    if (!streq(magic, "V32COM")) {
        printf("%s is not a V32DOS program\n", path);
        return;
    }
    sh_word(line, &p, kind, 16);
    if (streq(kind, "BUILTIN")) {
        sh_word(line, &p, name, 32);
        if (!sh_run_builtin(name, tail))
            printf("%s: the built-in command %s is missing\n", path, name);
    } else if (streq(kind, "DRIVER")) {
        sh_word(line, &p, name, 32);
        sh_run_driver(name, tail);
    } else if (streq(kind, "SHELL")) {
        printf("COMMAND.COM is already running\n");
    } else {
        printf("%s: program type %s is not supported\n", path, kind);
    }
}

/* ---- the internal commands -------------------------------------------------- */

/* PATH shows the search path; PATH a;b sets it (also PATH=a;b); PATH ;
 * clears it. */
static void sh_cmd_path(char *tail)
{
    int i = 0, j = 0;

    while (tail[i] == ' ' || tail[i] == '\t' || tail[i] == '=')
        i++;
    if (tail[i] == '\0') {
        if (dos_path[0] == '\0')
            printf("No Path\n");
        else
            printf("PATH=%s\n", dos_path);
        return;
    }
    if (tail[i] == ';' && tail[i + 1] == '\0') {
        dos_path[0] = '\0';
        return;
    }
    while (tail[i] != '\0' && j < DOS_LINE_MAX - 1) {
        dos_path[j] = upch(tail[i]);
        j++;
        i++;
    }
    dos_path[j] = '\0';
}

/* The commands that belong to the shell itself. 1 when `cmd` was one. */
static int sh_internal(char *cmd, char *tail)
{
    if (streq(cmd, "CD") || streq(cmd, "CHDIR")) {
        cmd_cd(tail);
        return 1;
    }
    if (streq(cmd, "PATH")) {
        sh_cmd_path(tail);
        return 1;
    }
    if (streq(cmd, "?")) {
        cmd_help();
        return 1;
    }
    if (streq(cmd, "EXIT")) {
        printf("Leaving V32DOS...\n");
        v32term_flush();
        exit(0);
    }
    if (tail[0] == '\0' && cmd[0] != '\0' && cmd[slen(cmd) - 1] == ':') {
        /* a bare device name (MEM:, C:, CART:...) switches devices */
        if (dos_setcwd(cmd) < 0)
            dos_print_error();
        return 1;
    }
    return 0;
}

/* ---- the command line --------------------------------------------------------- */

static void execute_line(char *line)
{
    char cmd[32];
    char tail[DOS_LINE_MAX];
    char path[DOS_MAX_PATH + 16];
    int i, j, k, sw;

    i = 0;
    while (line[i] == ' ' || line[i] == '\t')
        i++;
    if (line[i] == '\0')
        return;
    j = 0;
    sw = 0;
    while (line[i] != '\0' && line[i] != ' ' && line[i] != '\t' && j < 31) {
        /* DIR/W: a switch ends the command name (unless it is a path: C:/DOS/X) */
        if (line[i] == '/' && !sw) {
            for (k = 0; k < j; k++)
                if (cmd[k] == ':' || cmd[k] == '\\')
                    sw = 1;
            if (!sw)
                break;
        }
        cmd[j] = upch(line[i]);
        j++;
        i++;
    }
    cmd[j] = '\0';
    while (line[i] == ' ' || line[i] == '\t')
        i++;
    j = 0;
    while (line[i] != '\0' && j < DOS_LINE_MAX - 1) {
        tail[j] = line[i];
        j++;
        i++;
    }
    tail[j] = '\0';

    if (sh_internal(cmd, tail))
        return;
    if (sh_find(cmd, path)) {
        sh_exec_file(path, tail);
        return;
    }
    if (!sh_have_shell && sh_run_builtin(cmd, tail))
        return;                         /* no COMMAND.COM: the built-ins */
    printf("Bad command or file name\n");
}

/* ---- starting the shell ----------------------------------------------------- */

/* Is that file a COMMAND.COM (first line V32COM SHELL)? */
static int sh_check_shell(char *path)
{
    char line[DOS_LINE_MAX];
    char magic[16];
    char kind[16];
    int p = 0;

    if (!sh_exists(path) || !sh_read_line(path, line, DOS_LINE_MAX))
        return 0;
    sh_word(line, &p, magic, 16);
    sh_word(line, &p, kind, 16);
    return streq(magic, "V32COM") && streq(kind, "SHELL");
}

/* Boot, after CONFIG.SYS: find and check the command interpreter. */
static void sh_load_shell(void)
{
    char path[DOS_MAX_PATH + 16];

    sh_have_shell = 0;
    if (dos_shell_path[0] != '\0') {
        if (sh_check_shell(dos_shell_path)) {
            sh_have_shell = 1;
            printf("Command interpreter: %s\n", dos_shell_path);
            return;
        }
        printf("Bad or missing Command Interpreter: %s\n", dos_shell_path);
    } else {
        scopy(path, dfs_devname(dos_boot_dev));
        sappend(path, "\\COMMAND.COM");
        if (sh_check_shell(path)) {
            sh_have_shell = 1;
            printf("Command interpreter: %s\n", path);
            return;
        }
    }
    if (sh_check_shell("C:\\COMMAND.COM")) {
        sh_have_shell = 1;
        printf("Command interpreter: C:\\COMMAND.COM\n");
        return;
    }
    printf("No COMMAND.COM: using the built-in commands\n");
}

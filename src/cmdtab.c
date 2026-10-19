/* ****************************************************************************
 *  cmdtab.c -- the command files of the install disk. Included by v32dos.c
 *  before fs.c, which lists them in C:\DOS.
 *
 *  Every V32DOS command is a FILE: C:\DOS\DIR.COM, C:\DOS\COPY.COM... The
 *  shell (src/shell.c, "COMMAND.COM") finds one by searching the current
 *  directory and then PATH, opens it and reads its first line:
 *
 *      V32COM BUILTIN DIR        a stub naming a command built into the
 *                                cartridge
 *
 *      V32COM DRIVER BYTEADDR.SYS  the command of a driver module, which
 *                                is loaded from its file when it is run
 *
 *  so a command can be listed with DIR, copied, replaced by a file on the
 *  memory card that comes earlier in PATH, or aliased (a stub saying
 *  "V32COM BUILTIN DEL" named ZAP.COM). The stubs are generated at boot from
 *  the table below. A program that is code (a loadable module, src/loader.c)
 *  needs no stub: its .COM file is the program.
 *
 *  Commands that change the shell's own state are INTERNAL and have no file:
 *  CD, PATH, EXIT and the bare device name (see sh_internal).
 * ****************************************************************************/

#define DOS_STUBS 23

static char *stub_file[DOS_STUBS] = {
    "HELP.COM",  "CLS.COM",   "DIR.COM",    "MD.COM",    "MKDIR.COM",
    "RD.COM",    "RMDIR.COM", "TYPE.COM",   "COPY.COM",  "DEL.COM",
    "ERASE.COM", "REN.COM",   "EDIT.COM",   "FREE.COM",  "FORMAT.COM",
    "FDISK.COM", "BYTEADDR.COM", "DATE.COM", "TIME.COM", "ECHO.COM",
    "KBD.COM",   "VER.COM",   "BASIC.COM"
};

/* the built-in command each file names */
static char *stub_cmd[DOS_STUBS] = {
    "HELP",  "CLS",   "DIR",    "MD",    "MD",
    "RD",    "RD",    "TYPE",   "COPY",  "DEL",
    "DEL",   "REN",   "EDIT",   "FREE",  "FORMAT",
    "FDISK", "BYTEADDR", "DATE", "TIME", "ECHO",
    "KBD",   "VER",   "BASIC"
};

static char stub_text[DOS_STUBS][32];   /* the file contents, made at boot */

/* ...and the commands that are programs: loadable modules baked into the
 * cartridge as binary files (mod/modfiles.h, mod/build.sh) */
#define DOS_PROGS 1

static char *prog_file[DOS_PROGS] = { "HELLO.COM" };
static char *prog_data[DOS_PROGS];
static int prog_size[DOS_PROGS];

static void stub_make(void)
{
    int i;

    prog_data[0] = modfile_hello;
    prog_size[0] = MODFILE_HELLO_SIZE;

    for (i = 0; i < DOS_STUBS; i++) {
        if (streq(stub_cmd[i], "BYTEADDR")) {     /* a driver's command */
            scopy(stub_text[i], "V32COM DRIVER BYTEADDR.SYS\n");
            continue;
        }
        scopy(stub_text[i], "V32COM BUILTIN ");
        sappend(stub_text[i], stub_cmd[i]);
        sappend(stub_text[i], "\n");
    }
}

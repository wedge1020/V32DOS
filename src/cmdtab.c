/* ****************************************************************************
 *  cmdtab.c -- the command files of the install disk. Included by v32dos.c
 *  before fs.c, which lists them in C:\DOS.
 *
 *  Every V32DOS command is a FILE: C:\DOS\DIR.COM, C:\DOS\COPY.COM... The
 *  shell (src/shell.c, "COMMAND.COM") finds one by searching the current
 *  directory and then PATH, opens it and reads its first line:
 *
 *      V32COM BUILTIN DIR        a stub naming a command built into the
 *                                cartridge (the only kind there is so far)
 *
 *  so a command can be listed with DIR, copied, replaced by a file on the
 *  memory card that comes earlier in PATH, or aliased (a stub saying
 *  "V32COM BUILTIN DEL" named ZAP.COM). The stubs are generated at boot from
 *  the table below. A later kind of line, for a program that arrives as
 *  code, goes in the same place: see src/shell.c, sh_exec_file.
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

static void stub_make(void)
{
    int i;

    for (i = 0; i < DOS_STUBS; i++) {
        scopy(stub_text[i], "V32COM BUILTIN ");
        sappend(stub_text[i], stub_cmd[i]);
        sappend(stub_text[i], "\n");
    }
}

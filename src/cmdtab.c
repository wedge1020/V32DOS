/* ****************************************************************************
 *  cmdtab.c -- the command files of the install disk. Included by V32DOS.c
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
 *  Most commands are PROGRAMS: loadable modules (mod/*.c) baked in as
 *  binary files of the same directory (ECHO.COM, TYPE.COM, BASIC.COM...).
 *  They need no stub; the code is in the file, and a file of the same name
 *  earlier in PATH wins. Some of the older ones also keep built-in code in
 *  the cartridge, as the fallback when COMMAND.COM is unusable (shell.c,
 *  sh_have_shell); HELP, KBD, FORMAT, FDISK, EDIT and BASIC are programs
 *  only. In the kernel built into V32BIOS (-DV32DOS_ROMHOST) no module is
 *  baked in (mod/modnone.h: every size 0, and such a file is not listed);
 *  B:\DOS, the ROM volume, has them all.
 *
 *  Commands that change the shell's own state are INTERNAL and have no file:
 *  CD, PATH, EXIT and the bare device name (see sh_internal).
 * ****************************************************************************/

#define DOS_STUBS 6

static char *stub_file[DOS_STUBS] = {
    "MKDIR.COM", "RMDIR.COM", "ERASE.COM", "BYTEADDR.COM", "SPACESAVE.COM", "V32DEV.COM"
};

/* the built-in command each file names */
static char *stub_cmd[DOS_STUBS] = {
    "MD",    "RD",     "DEL",   "BYTEADDR", "SPACESAVE", "V32DEV"
};

static char stub_text[DOS_STUBS][32];   /* the file contents, made at boot */

/* ...and the commands that are programs: loadable modules baked into the
 * cartridge as binary files (mod/modfiles.h, mod/build.sh) */
#define DOS_PROGS 37

static char *prog_file[DOS_PROGS] = {
    "HELLO.COM",
    "ECHO.COM",
    "VER.COM",
    "CLS.COM",
    "DATE.COM",
    "TIME.COM",
    "TYPE.COM",
    "MD.COM",
    "RD.COM",
    "REN.COM",
    "FREE.COM",
    "DIR.COM",
    "COPY.COM",
    "DEL.COM",
    "SYS.COM",
    "BOOTDEMO.SYS",
    "KEYS.COM",
    "ZM.COM",
    "ASM.COM",
    "RAMDISK.COM",
    "MEM.COM",
    "SETUP.COM",
    "MOVE.COM",
    "HELP.COM",
    "KBD.COM",
    "FORMAT.COM",
    "FDISK.COM",
    "EDIT.COM",
    "BASIC.COM",
    "FIND.COM",
    "SORT.COM",
    "MORE.COM",
    "CHKDSK.COM",
    "DEFRAG.COM",
    "TREE.COM",
    "FC.COM",
    "XCOPY.COM"
};
static char *prog_data[DOS_PROGS];
static int prog_size[DOS_PROGS];

static void stub_make(void)
{
    int i;

    prog_data[0] = modfile_hello;
    prog_size[0] = MODFILE_HELLO_SIZE;
    prog_data[1] = modfile_echo;
    prog_size[1] = MODFILE_ECHO_SIZE;
    prog_data[2] = modfile_ver;
    prog_size[2] = MODFILE_VER_SIZE;
    prog_data[3] = modfile_cls;
    prog_size[3] = MODFILE_CLS_SIZE;
    prog_data[4] = modfile_date;
    prog_size[4] = MODFILE_DATE_SIZE;
    prog_data[5] = modfile_time;
    prog_size[5] = MODFILE_TIME_SIZE;
    prog_data[6] = modfile_type;
    prog_size[6] = MODFILE_TYPE_SIZE;
    prog_data[7] = modfile_md;
    prog_size[7] = MODFILE_MD_SIZE;
    prog_data[8] = modfile_rd;
    prog_size[8] = MODFILE_RD_SIZE;
    prog_data[9] = modfile_ren;
    prog_size[9] = MODFILE_REN_SIZE;
    prog_data[10] = modfile_free;
    prog_size[10] = MODFILE_FREE_SIZE;
    prog_data[11] = modfile_dir;
    prog_size[11] = MODFILE_DIR_SIZE;
    prog_data[12] = modfile_copy;
    prog_size[12] = MODFILE_COPY_SIZE;
    prog_data[13] = modfile_del;
    prog_size[13] = MODFILE_DEL_SIZE;
    prog_data[14] = modfile_sys;
    prog_size[14] = MODFILE_SYS_SIZE;
    prog_data[15] = modfile_bootdemo;
    prog_size[15] = MODFILE_BOOTDEMO_SIZE;
    prog_data[16] = modfile_keys;
    prog_size[16] = MODFILE_KEYS_SIZE;
    prog_data[17] = modfile_zm;
    prog_size[17] = MODFILE_ZM_SIZE;
    prog_data[18] = modfile_asm;
    prog_size[18] = MODFILE_ASM_SIZE;
    prog_data[19] = modfile_ramdisk;
    prog_size[19] = MODFILE_RAMDISK_SIZE;
    prog_data[20] = modfile_mem;
    prog_size[20] = MODFILE_MEM_SIZE;
    prog_data[21] = modfile_setup;
    prog_size[21] = MODFILE_SETUP_SIZE;
    prog_data[22] = modfile_move;
    prog_size[22] = MODFILE_MOVE_SIZE;
    prog_data[23] = modfile_help;
    prog_size[23] = MODFILE_HELP_SIZE;
    prog_data[24] = modfile_kbd;
    prog_size[24] = MODFILE_KBD_SIZE;
    prog_data[25] = modfile_format;
    prog_size[25] = MODFILE_FORMAT_SIZE;
    prog_data[26] = modfile_fdisk;
    prog_size[26] = MODFILE_FDISK_SIZE;
    prog_data[27] = modfile_edit;
    prog_size[27] = MODFILE_EDIT_SIZE;
    prog_data[28] = modfile_basic;
    prog_size[28] = MODFILE_BASIC_SIZE;
    prog_data[29] = modfile_find;
    prog_size[29] = MODFILE_FIND_SIZE;
    prog_data[30] = modfile_sort;
    prog_size[30] = MODFILE_SORT_SIZE;
    prog_data[31] = modfile_more;
    prog_size[31] = MODFILE_MORE_SIZE;
    prog_data[32] = modfile_chkdsk;
    prog_size[32] = MODFILE_CHKDSK_SIZE;
    prog_data[33] = modfile_defrag;
    prog_size[33] = MODFILE_DEFRAG_SIZE;
    prog_data[34] = modfile_tree;
    prog_size[34] = MODFILE_TREE_SIZE;
    prog_data[35] = modfile_fc;
    prog_size[35] = MODFILE_FC_SIZE;
    prog_data[36] = modfile_xcopy;
    prog_size[36] = MODFILE_XCOPY_SIZE;

    for (i = 0; i < DOS_STUBS; i++) {
        if (streq(stub_cmd[i], "BYTEADDR")) {     /* a driver's command */
            scopy(stub_text[i], "V32COM DRIVER BYTEADDR.SYS\n");
            continue;
        }
        if (streq(stub_cmd[i], "SPACESAVE")) {
            scopy(stub_text[i], "V32COM DRIVER SPACESAVE.SYS\n");
            continue;
        }
        if (streq(stub_cmd[i], "V32DEV")) {
            scopy(stub_text[i], "V32COM DRIVER V32DEV.SYS\n");
            continue;
        }
        scopy(stub_text[i], "V32COM BUILTIN ");
        sappend(stub_text[i], stub_cmd[i]);
        sappend(stub_text[i], "\n");
    }
}

/* ****************************************************************************
 *  bootdemo.c -- a boot image that proves its own relocation.
 *
 *  Build:  v32mod -b -o BOOTDEMO.SYS mod/bootdemo.c      Install:  SYS BOOTDEMO.SYS
 *
 *  A boot image is an ordinary v32c program that knows nothing of V32DOS: no
 *  `os`, no libc (the BIOS runs it with nothing under it). What it needs
 *  from the machine it takes by itself, through the video, sound and input
 *  ports. This one does nothing visible: it leaves a few words in RAM at
 *  0x200000 that a test can read, and each uses a different kind of
 *  address, so a BIOS that relocates wrongly gets a wrong word:
 *
 *    [0]  0xB007                  the image ran
 *    [1]  counter + 1 = 42        a data address stored in a global (pointer)
 *    [2]  'r'                     a string literal (a code-space address)
 *    [3]  table[2] = 30           an array of constants and its own address
 *    [4]  helper(5) = 25          a call through a function pointer
 * ****************************************************************************/

int counter = 41;
int *where = &counter;
char *text = "relocated string";
int table[3] = {10, 20, 30};

static int square(int x)
{
    return x * x;
}

int (*fn)(int) = square;

void main(void)
{
    int *mailbox = (int *)0x200000;

    *where = *where + 1;
    mailbox[0] = 0xB007;
    mailbox[1] = counter;
    mailbox[2] = text[0];
    mailbox[3] = table[2];
    mailbox[4] = fn(5);
}

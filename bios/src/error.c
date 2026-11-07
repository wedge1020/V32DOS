////////////////////////////////////////////////////////////////////////////////////////
//
// error.c - the hardware error screen
//
// When the CPU hits an error the console starts the BIOS over at its first word, which
// calls error_handler() with
//
//   R0 = error code     R1 = address of the instruction after the one at fault
//   R2 = the instruction at fault        R3 = its immediate word
//
////////////////////////////////////////////////////////////////////////////////////////

#define  ERROR_SCRATCH           0x003FFFF0

// The fault vector (docs/BOOT.md, "The fault vector"): a program that wants hardware errors passed on to it, instead
// of the error screen, puts the address of an `int handler (void)` in TRAP_VECTOR, that address XOR TRAP_MAGIC in
// TRAP_KEY and the top of a stack for it in TRAP_STACK (0: the BIOS's scratch stack). The BIOS clears TRAP_VECTOR and
// TRAP_KEY (an error inside the handler shows the screen), switches to that stack, calls the handler and continues at
// the address it returns (0: the error screen). The four words above are saved first, as always. TRAP_SAVE is the BIOS's
// own cell. The key is what tells an armed vector from the junk a deep stack leaves in these cells (they lie in the top
// of RAM, where every program's stack starts): without a matching key the error screen is shown, as it always was.
// This code keeps nothing in C variables: they share RAM with the program, which owns it all by now.
#define  TRAP_MAGIC              0x4E495846
#define  TRAP_KEY                0x003FFFEC
#define  TRAP_STACK              0x003FFFED
#define  TRAP_VECTOR             0x003FFFEE
#define  TRAP_SAVE               0x003FFFEF
#define  ERROR_STACK_TOP         0x003FFF8F

static int *error_name (int code)
{
    switch (code)
    {
        case 0:  return "Memory read failed";
        case 1:  return "Memory write failed";
        case 2:  return "Invalid memory address";
        case 3:  return "Invalid instruction opcode";
        case 4:  return "Invalid register";
        case 5:  return "Invalid port number";
        case 6:  return "Division by zero";
        case 7:  return "Invalid input port";
        case 8:  return "Invalid output port";
        case 9:  return "Invalid IN to a closed port";
        case 10: return "Invalid texture ID";
        case 11: return "Invalid sound ID";
        case 12: return "Invalid region ID";
        case 13: return "Invalid channel ID";
        case 14: return "Invalid gamepad ID";
        case 15: return "Math domain error";
    }
    return "Unknown error";
}

void bios_hardware_error_screen (Bios *self)
{
}

static void report_error (void)
{
    int   buffer[64];
    Text  line;
    int  *scratch  = (int *) ERROR_SCRATCH;
    int   code     = scratch[0];

    while (TRUE)
    {
        ui_begin ();
        ui_clear (COLOR_ERROR_BG);
        ui_logo  (6, 4, 1.0);
        ui_text  (12, 1, "V32BIOS - Hardware error", COLOR_POST_BRIGHT);
        ui_text  (12, 2, "The console stopped the program", COLOR_POST_TEXT);

        text_init (&line, buffer);
        text_str (&line, "Error ");
        text_dec (&line, code);
        text_str (&line, ": ");
        text_str (&line, error_name (code));
        ui_text   (2, 6, text_text (&line), COLOR_BAD);

        text_init (&line, buffer);
        text_str (&line, "R0 (error code)          : ");
        text_hex32 (&line, scratch[0]);
        ui_text   (2, 8, text_text (&line), COLOR_POST_BRIGHT);
        text_init (&line, buffer);
        text_str (&line, "R1 (address after fault) : ");
        text_hex32 (&line, scratch[1]);
        ui_text   (2, 9, text_text (&line), COLOR_POST_BRIGHT);
        text_init (&line, buffer);
        text_str (&line, "R2 (instruction)         : ");
        text_hex32 (&line, scratch[2]);
        ui_text   (2, 10, text_text (&line), COLOR_POST_BRIGHT);
        text_init (&line, buffer);
        text_str (&line, "R3 (immediate)           : ");
        text_hex32 (&line, scratch[3]);
        ui_text   (2, 11, text_text (&line), COLOR_POST_BRIGHT);

        ui_text   (2, 15, "Reset the console to continue.", COLOR_POST_TEXT);
        end_frame ();
    }
}

// continue where the handler said (its result is in TRAP_SAVE), or show the screen if it said 0
static void trap_continue (void)
{
    int target = *(int *) TRAP_SAVE;

    if (target != 0)
    {
        asm
        {
            "MOV  R10, {target}"
            "JMP  R10"
        }
    }
    init_regions ();
    report_error ();
}

// the entry point of the hardware; the name is fixed by the compiler
void error_handler ()
{
    asm
    {
        "MOV  [0x003FFFF0], R0"
        "MOV  [0x003FFFF1], R1"
        "MOV  [0x003FFFF2], R2"
        "MOV  [0x003FFFF3], R3"
        "MOV  R14,          0x003FFF8F"
        "MOV  R15,          0x003FFF8F"
    }

    if ((*(int *) TRAP_VECTOR != 0) && (*(int *) TRAP_KEY == (*(int *) TRAP_VECTOR ^ TRAP_MAGIC)))
    {
        if (*(int *) TRAP_STACK == 0)
        {
            *(int *) TRAP_STACK = ERROR_STACK_TOP;
        }
        asm
        {
            "MOV  R0, [0x003FFFEE]"
            "MOV  [0x003FFFEF], R0"
            "MOV  R1, 0"
            "MOV  [0x003FFFEE], R1"
            "MOV  [0x003FFFEC], R1"
            "MOV  R14, [0x003FFFED]"
            "MOV  R15, [0x003FFFED]"
            "MOV  R0, [0x003FFFEF]"
            "CALL R0"
            "MOV  [0x003FFFEF], R0"
        }
        trap_continue ();
    }

    init_regions ();
    report_error ();
}

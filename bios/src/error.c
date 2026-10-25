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

    init_regions ();
    report_error ();
}

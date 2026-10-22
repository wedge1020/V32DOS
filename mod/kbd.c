/* ****************************************************************************
 *  kbd.c -- KBD: show or set the gamepad port the v32kbd keyboard is on, as a
 *  loadable PROGRAM (C:\DOS\KBD.COM). Needs API version 10.
 *
 *    KBD       say which port and whether a keyboard answers there
 *    KBD 0-3   use that port (0 is "Gamepad 1")
 * ****************************************************************************/

#include "dosmod.h"
#include "modio.h"

void main(void)
{
    char *t = os->args;
    int port, i = 0;

    while (t[i] == ' ' || t[i] == '\t')
        i++;
    port = os->kbd_port(-1);
    if (t[i] == '\0') {
        if (os->kbd_connected())
            printf("v32kbd device on gamepad port %d (Gamepad %d): connected\n", port, port + 1);
        else
            printf("No device on gamepad port %d (Gamepad %d).\n", port, port + 1);
        printf("Change it with: KBD 0-3\n");
        return;
    }
    if (t[i] < '0' || t[i] > '3' || (t[i + 1] != '\0' && t[i + 1] != ' ' && t[i + 1] != '\t')) {
        printf("Port must be 0 to 3\n");
        os->set_errorlevel(1);
        return;
    }
    port = t[i] - '0';
    os->kbd_port(port);
    printf("Keyboard port set to %d (Gamepad %d)\n", port, port + 1);
}

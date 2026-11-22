/* assert.h -- for a program built with CC (C:\INC\ASSERT.H): a failed assert prints the condition and the line, sets
 * errorlevel 2 and goes on (there is no abort on the console: the program ends by returning from main). NDEBUG turns it off. */
#ifndef _V32DOS_ASSERT_H
#define _V32DOS_ASSERT_H
#undef assert
#ifdef NDEBUG
#define assert(c) ((void)0)
#else
#define assert(c) ((c) ? (void)0 : (os->puts("assertion failed: " #c "\n"), os->set_errorlevel(2), os->puts("  line "), os->putd(__LINE__), os->putc('\n')))
#endif
#endif

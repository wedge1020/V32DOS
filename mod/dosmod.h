/* ****************************************************************************
 *  dosmod.h -- include this first in the source of a V32DOS module.
 *
 *  A module is a program of its own, built by tools/v32mod (see there and
 *  src/loader.c for how it is loaded). Its rules:
 *
 *    - it is written in plain C (the dialect v32c reads), with NO libc: no
 *      printf, malloc or string.h -- the libc has state of its own, which a
 *      second copy inside the module would not share with V32DOS. What the
 *      system offers is in `struct dos_api` (dosapi.h); this header turns
 *      the names V32DOS's own sources use (dfs_wread, dfs_dir, upch...) into
 *      calls through it, so code can be shared between the two sides.
 *    - `os` below is the FIRST global of the module (word 0 of its data):
 *      the loader sets it after the module's globals are initialized and
 *      before main runs, so nothing may use os during initialization.
 *    - main() is the entry point. A DRIVER module (v32mod -d) fills in a
 *      struct dos_driver and passes it to os->driver_register(), then
 *      returns: the module stays resident. A PROGRAM module (v32mod -p) is
 *      a command: main() does its work, reading its arguments from os->args,
 *      and when it returns the module's memory is freed.
 *    - functions that V32DOS will call later (a driver's) are stored in the
 *      struct as pointers; they run on the caller's stack.
 * ****************************************************************************/

#include "dosapi.h"

struct dos_api *os;                     /* word 0: set by the loader */

#define dfs_wread           os->dfs_wread
#define dfs_wwrite          os->dfs_wwrite
#define dfs_devname         os->dfs_devname
#define dfs_unit            os->dfs_unit
#define dfs_driver_changed  os->dfs_driver_changed
#define dos_dev_by_name     os->dos_dev_by_name
#define dos_driver_register os->driver_register
#define dos_driver_load     os->driver_load
#define dfs_state           os->state
#define dfs_locked          os->locked
#define dfs_dir             os->dirs
#define upch                os->upch
#define streq               os->streq
#define slen                os->slen
#define scopy               os->scopy
#define sappend             os->sappend

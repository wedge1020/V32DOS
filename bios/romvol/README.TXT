This is V32BIOS's ROM disk, B:, the V32DOS install source. SETUP.COM installs
V32DOS from here onto the memory card. The text below is C:\README.TXT.

V32DOS 1.1 -- a DOS for the Vircon32 fantasy console

DEVICES
  M: (MEM:, MEMCARD:)  the memory card, kept between sessions
  MEM2: MEM3: MEM4:    more volumes of a partitioned card (FDISK, P)
  R: (RAM:)            the RAM disk, emptied at power off
  C: (CART:)           this install disk, read-only
  B: (BIOS:)           the BIOS ROM disk (with V32BIOS), read-only
  D: (DISK:)           a host disk: DISK2: DISK3: DISK4: too (V32DEV.SYS)

GETTING STARTED
  1. Insert a memory card.
  2. Run FDISK and prepare MEM: (this erases the card).
  3. Copy the starter files onto it:
       COPY C:\AUTOEXEC.BAT MEM:
       COPY C:\CONFIG.SYS MEM:
  4. Edit them to taste:  EDIT MEM:\AUTOEXEC.BAT
  5. Restart. V32DOS now boots from MEM:.

BYTE ADDRESSING
  CONFIG.SYS is read at every boot. With the line
       DEVICE=BYTEADDR.SYS
  in it, RAM disks are made four bytes to a word, four times the room,
  and FORMAT MEM2: /B (or the B answer of FDISK's P) makes such a
  volume of the card; a volume keeps the addressing it has. Read
  C:\BYTEADDR.TXT.

COMPRESSED VOLUMES
  DEVICE=SPACESAVE.SYS (see the REM in C:\CONFIG.SYS) lets a volume of
  the card be compressed, 2 to 6 times: FORMAT MEM2: /S4. The volume
  you boot from cannot be. SPACESAVE shows how they are doing.

Without a formatted card in the slot V32DOS boots from CART:
and runs the AUTOEXEC.BAT found here.

COMMANDS ARE FILES
  C:\COMMAND.COM is the command interpreter, and each command is a
  small file in C:\DOS (DIR C:\DOS). Typing a name looks for NAME.COM
  and then NAME.BAT in the current directory, then along PATH (see
  PATH; the default is M:\DOS;C:\DOS). A file of your own on the card
  in M:\DOS comes before the one here, and CONFIG.SYS can name another
  interpreter with SHELL=.

Type HELP for the command list.

# Ideas not done yet

Open items collected from older session notes (October 2026) that are not covered elsewhere. Done work is in
[CHANGES.md](../CHANGES.md); requests to the upstream tools are in [PROPOSAL-STATUS.md](PROPOSAL-STATUS.md).

## Commands and programs
- **ZASM.COM**: a Z-machine assembler (text -> `.z3`) for small adventures made entirely inside V32DOS, the companion of
  `ZM.COM`. Real Zork source (ZIL) still needs ZILF on the host.
- **Runtime handlers**: let the shell map an extension to a runtime, so `ZORK1.Z3` runs `ZM` and `NIBBLES.BAS` runs `BASIC`.
  Today `sh_find` (`src/shell.c`) refuses any extension other than `.COM` and `.BAT`.
- **ZM extras**: Z-machine version 5 (many more games; ZM plays version 3 only), a save-file picker, a `GAMES` directory.

## SpaceSave
- Compress the boot volume (needs the engine inside the V32DOS kernel, since `CONFIG.SYS` is read before `SPACESAVE.SYS`
  loads; see [SPACESAVE.md](SPACESAVE.md)).
- Per-file compression, and recompression in the background (today `DEFRAG` does it on request).

## To check
- Listen to the BIOS `TONE` cell (BEEP/SOUND/PLAY with no cartridge, kernel running from `B:`) on an emulator with real audio
  or on hardware: so far it was only verified from the wave data.

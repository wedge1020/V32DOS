romvol-extra/ -- files for B:, the BIOS ROM disk

Everything in this directory (except this file) is copied into romvol/ by tools/stageromvol.py and ends up on B:
under the same path:

    romvol-extra/EXAMPLES/BAS/MYGAME.BAS      ->   B:\EXAMPLES\BAS\MYGAME.BAS

B:\EXAMPLES\BAS and B:\EXAMPLES\ASM are filled from the V32DOS project's examples/ (GORILLA.BAS, NIBBLES.BAS,
SHAKEOUT.BAS, HELLO.ASM) and need nothing here. Mind the room: the BIOS code and the ROM volume share a 393,216-word
window (see docs/BOOT.md); `make` prints the figures. Only put files here that you may distribute -- or, for a BIOS that is only for yourself, tools/getzork.sh --bios (in the V32DOS project) puts the Zork I story file in GAMES/ here.

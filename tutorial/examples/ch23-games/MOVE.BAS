' MOVE.BAS -- a box the gamepad moves (the same program as MOVE.C and MOVE.ASM)
'   BASIC MOVE.BAS
' D-pad (or the arrows / WASD) moves, A (Space) beeps, Y (Esc) goes back to DOS.
CONST BLEFT = 0, BRIGHT = 1, BUP = 2, BDOWN = 3, BA = 4, BY = 7
CONST SIZE = 32, SPEED = 4
SCREEN 9
LINE (0, 0)-(639, 349), 1, BF
px = 304: py = 164: beeps = 0
DO
  qx = px: qy = py
  px = px + SPEED * (PAD(BLEFT) - PAD(BRIGHT))
  py = py + SPEED * (PAD(BUP) - PAD(BDOWN))
  IF px < 0 THEN px = 0
  IF px > 639 - SIZE THEN px = 639 - SIZE
  IF py < 40 THEN py = 40
  IF py > 349 - SIZE THEN py = 349 - SIZE
  IF PADPRESSED(BA) THEN SOUND 880, 2: beeps = beeps + 1
  IF px <> qx OR py <> qy THEN LINE (qx, qy)-(qx + SIZE - 1, qy + SIZE - 1), 1, BF
  LINE (px, py)-(px + SIZE - 1, py + SIZE - 1), 14, BF
  LOCATE 1, 1: PRINT "BEEPS"; beeps
  VSYNC
LOOP UNTIL PADPRESSED(BY)
SCREEN 0
PRINT "The box stopped at " + LTRIM$(STR$(px)) + "," + LTRIM$(STR$(py)) + " after " + LTRIM$(STR$(beeps)) + " beeps."

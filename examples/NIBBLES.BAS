10 ' Q B a s i c   N i b b l e s   --   V32BASIC edition
20 ' Copyright (C) Microsoft Corporation 1990   (original QBasic NIBBLES.BAS)
30 '
40 ' Nibbles is a game for one or two players. Navigate your snakes
50 ' around the game board trying to eat up numbers while avoiding
60 ' running into walls or other snakes. The more numbers you eat up,
70 ' the more points you gain and the longer your snake becomes.
80 '
90 ' Run it with:   BASIC NIBBLES.BAS
100 '
110 ' PORT NOTES
120 ' ----------
130 ' Adapted from the QBasic sample for the V32DOS BASIC interpreter:
140 '  - Every SUB / FUNCTION is a GOSUB routine (index below). Parameters
150 '    and results travel in global variables named after the routine
160 '    (CtRow, SxR, FmV ...). Each routine ends with a single RETURN.
170 '  - TYPE is gone: the snakes are parallel arrays SnRow(1 TO 2),
180 '    SnCol, SnDir ... and the snake bodies are BodyR/BodyC, 1000
190 '    entries per snake (snake 2 starts at index 1000).
200 '  - The playing field is drawn on the EGA graphics screen (SCREEN 9)
210 '    instead of text half-blocks: the V32 text layer paints a whole
220 '    cell, so it cannot carry a moving picture. The field is still 80
230 '    columns wide (8 pixels each). A text row is 15 pixels, so a text
240 '    row still holds two field rows, as in the original.
250 '  - The V32 text screen has 24 rows, not 25, so the field is 46 rows
260 '    high instead of 50 (top wall on row 3, bottom wall on row 46).
270 '    The level layouts were moved to fit; the shapes are the same.
280 '  - The number the snakes chase is drawn with line segments, not
290 '    printed, for the same reason.
300 '  - The message boxes use + - | instead of the IBM box characters,
310 '    and the key symbols on the title screen are ^ v < >.
320 '  - Ar() only holds "occupied" flags; colours are never read back.
330 '    The wall rectangles are remembered so the screen can be redrawn
340 '    after a message box (a box is text, and text can only be wiped
350 '    off the graphics screen by a CLS).
360 '  - Speed: QBasic timed an empty loop to calibrate its delay. That
370 '    works out to (100 - skill) * 2 + 1 half milliseconds per step,
380 '    which is Dly! here, waited out with TIMER. The interpreter cannot
390 '    go faster than about one step per few frames, so the top skill
400 '    levels all run at its limit.
410 '  - "Increase game speed" now works (the original tested for "P"
420 '    instead of "Y"). A dead snake no longer leaves stale entries
430 '    in its body array.
440 '  - Scores print in the original #,###,#00 format: the last two
450 '    digits are literal zeros. Caps/Num/Scroll lock handling is gone.
460 '
470 ' ROUTINE INDEX
480 '   Center 1010, Set 1110, SetColors 1210, Intro 1310
490 '   SparklePause 1610, GetInputs 2010, DrawScreen 2410
500 '   PlayNibbles 2510, Level 3210, Walls 3410, Starts 4010
510 '   WallRect 4310, WallAdd 4430, FlagRect 4510
520 '   DrawRect 4710
530 '   PlaceNumber 4910, EraseSnake 5110, HandleKey 5210
540 '   EatNumber 5410, PlayerDies 5710, MoveSnake 5810
550 '   ClearNum 6010, DrawDigit 6110, SpacePause 6310
560 '   PrintScore 6510, Format 6710, RedrawAll 6910
570 '   StillWantsToPlay 7210
580 '
590 DEFINT A-Z
600 ' Variables are looked up by a linear search, so the ones the game
610 ' loop uses on every step are created first.
620 a = 0: d = 0: Idx = 0: Hit = 0: Hd = 0: tail = 0: Bg = 0
630 SxR = 0: SxC = 0: SxCol = 0: SxI = 0: SxX = 0: SxY1 = 0: SxY2 = 0
640 NumPlayers = 1: NumRow = 0: NumCol = 0: SisRow = 0: Number = 1
650 TRUE = -1: FALSE = 0: NoNum = TRUE: PlayerDied = FALSE
660 K$ = "": U$ = "": Kc = 0: CurLevel = 1: NW = 0
670 Dly! = 0.1: Spd! = 0.1: CurSpd! = 0.1: TNext! = 0
680 STARTOVER = 1: SAMELEVEL = 2: NEXTLEVEL = 3: MAXLEN = 1000
690 DIM Ct(1 TO 6)
700 DIM Ar(1 TO 3680)
710 DIM BodyR(0 TO 1999), BodyC(0 TO 1999)
720 DIM SnHead(1 TO 2), SnLen(1 TO 2), SnRow(1 TO 2), SnCol(1 TO 2)
730 DIM SnDir(1 TO 2), SnLives(1 TO 2), SnScore(1 TO 2), SnColor(1 TO 2)
740 DIM SnAlive(1 TO 2)
750 DIM WrR1(1 TO 300), WrC1(1 TO 300), WrR2(1 TO 300), WrC2(1 TO 300)
760 DIM WrS(1 TO 300), WrK(1 TO 300)
770 DIM DgMask(0 TO 9)
780 DgMask(0) = 63: DgMask(1) = 6: DgMask(2) = 91: DgMask(3) = 79
790 DgMask(4) = 102: DgMask(5) = 109: DgMask(6) = 125: DgMask(7) = 7
800 DgMask(8) = 127: DgMask(9) = 111
810 '
820 GOSUB 1310
830 GOSUB 2010
840 GOSUB 1210
850 RANDOMIZE
860 GOSUB 2410
870 DO
880   GOSUB 2510
890   GOSUB 7210
900 LOOP WHILE SwAgain
910 SCREEN 0
920 COLOR 7, 0
930 CLS
940 END
1000 ' Center: CtRow, CtText$ -- text centered on a row
1010 LOCATE CtRow, (80 - LEN(CtText$)) \ 2 + 1
1020 PRINT CtText$;
1030 RETURN
1100 ' Set: SxR, SxC, SxCol -- one field point (row 1-46, column 1-80)
1110 SxI = (SxR - 1) * 80 + SxC
1120 IF SxCol = Bg THEN Ar(SxI) = 0 ELSE Ar(SxI) = 1
1130 SxX = (SxC - 1) * 8
1140 SxY1 = 15 * ((SxR - 1) \ 2) + 7 * (1 - (SxR MOD 2))
1150 SxY2 = SxY1 + 7 - (SxR MOD 2)
1160 LINE (SxX, SxY1)-(SxX + 7, SxY2), SxCol, BF
1170 RETURN
1200 ' SetColors: snake1 snake2 walls background dialog-fore dialog-back
1210 IF Monitor$ = "M" THEN
1220   Ct(1) = 15: Ct(2) = 7: Ct(3) = 7: Ct(4) = 0: Ct(5) = 15: Ct(6) = 0
1230 ELSE
1240   Ct(1) = 14: Ct(2) = 13: Ct(3) = 12: Ct(4) = 1: Ct(5) = 15: Ct(6) = 4
1250 END IF
1260 Bg = Ct(4)
1270 RETURN
1300 ' Intro: title screen
1310 SCREEN 0
1320 COLOR 15, 0
1330 CLS
1340 CtRow = 4: CtText$ = "Q B a s i c   N i b b l e s": GOSUB 1010
1350 COLOR 7
1360 CtRow = 6: CtText$ = "Copyright (C) Microsoft Corporation 1990": GOSUB 1010
1370 CtRow = 8: CtText$ = "Nibbles is a game for one or two players.  Navigate your snakes": GOSUB 1010
1380 CtRow = 9: CtText$ = "around the game board trying to eat up numbers while avoiding": GOSUB 1010
1390 CtRow = 10: CtText$ = "running into walls or other snakes.  The more numbers you eat up,": GOSUB 1010
1400 CtRow = 11: CtText$ = "the more points you gain and the longer your snake becomes.": GOSUB 1010
1410 CtRow = 13: CtText$ = " Game Controls ": GOSUB 1010
1420 CtRow = 15: CtText$ = "  General             Player 1               Player 2    ": GOSUB 1010
1430 CtRow = 16: CtText$ = "                        (Up)                   (Up)      ": GOSUB 1010
1440 CtRow = 17: CtText$ = "P - Pause                ^                      W       ": GOSUB 1010
1450 CtRow = 18: CtText$ = "                     (Left) <   > (Right)   (Left) A   D (Right)  ": GOSUB 1010
1460 CtRow = 19: CtText$ = "                         v                      S       ": GOSUB 1010
1470 CtRow = 20: CtText$ = "                       (Down)                 (Down)     ": GOSUB 1010
1480 CtRow = 23: CtText$ = "V32BASIC edition": GOSUB 1010
1490 CtRow = 24: CtText$ = "Press any key to continue": GOSUB 1010
1500 PLAY "MBT160O1L8CDEDCDL4ECC"
1510 GOSUB 1610
1520 RETURN
1600 ' SparklePause: flashing border for the intro screen
1610 COLOR 4, 0
1620 Sp$ = ""
1630 FOR Si = 1 TO 17
1640   Sp$ = Sp$ + "*    "
1650 NEXT Si
1660 WHILE INKEY$ <> ""
1670 WEND
1680 Sk$ = ""
1690 WHILE Sk$ = ""
1700   FOR Sa = 1 TO 5
1710     LOCATE 1, 1
1720     PRINT MID$(Sp$, Sa, 80);
1730     LOCATE 22, 1
1740     PRINT MID$(Sp$, 6 - Sa, 80);
1750     FOR Sb = 2 TO 21
1760       Sc = (Sa + Sb) MOD 5
1770       IF Sc = 1 THEN
1780         LOCATE Sb, 80
1790         PRINT "*";
1800         LOCATE 23 - Sb, 1
1810         PRINT "*";
1820       ELSE
1830         LOCATE Sb, 80
1840         PRINT " ";
1850         LOCATE 23 - Sb, 1
1860         PRINT " ";
1870       END IF
1880     NEXT Sb
1890   NEXT Sa
1900   Sk$ = INKEY$
1910 WEND
1920 RETURN
2000 ' GetInputs: players, skill, speed-up, monitor
2010 COLOR 7, 0
2020 CLS
2030 DO
2040   LOCATE 5, 47: PRINT SPACE$(34);
2050   LOCATE 5, 20
2060   INPUT "How many players (1 or 2)"; Num$
2070 LOOP UNTIL VAL(Num$) = 1 OR VAL(Num$) = 2
2080 NumPlayers = VAL(Num$)
2090 LOCATE 8, 21: PRINT "Skill level (1 to 100)"
2100 LOCATE 9, 22: PRINT "1   = Novice"
2110 LOCATE 10, 22: PRINT "90  = Expert"
2120 LOCATE 11, 22: PRINT "100 = Twiddle Fingers"
2130 LOCATE 12, 15: PRINT "(Computer speed may affect your skill level)"
2140 DO
2150   LOCATE 8, 44: PRINT SPACE$(35);
2160   LOCATE 8, 43
2170   INPUT Skill$
2180 LOOP UNTIL VAL(Skill$) >= 1 AND VAL(Skill$) <= 100
2190 Skill = VAL(Skill$)
2200 Dly! = ((100 - Skill) * 2 + 1) / 2000
2210 DO
2220   LOCATE 15, 56: PRINT SPACE$(25);
2230   LOCATE 15, 15
2240   INPUT "Increase game speed during play (Y or N)"; Diff$
2250   Diff$ = UCASE$(Diff$)
2260 LOOP UNTIL Diff$ = "Y" OR Diff$ = "N"
2270 DO
2280   LOCATE 17, 46: PRINT SPACE$(34);
2290   LOCATE 17, 17
2300   INPUT "Monochrome or color monitor (M or C)"; Monitor$
2310   Monitor$ = UCASE$(Monitor$)
2320 LOOP UNTIL Monitor$ = "M" OR Monitor$ = "C"
2330 RETURN
2400 ' DrawScreen: switch to the graphics screen
2410 SCREEN 9
2420 COLOR Ct(1), Ct(4)
2430 CLS
2440 CtRow = 1: CtText$ = "Nibbles!": GOSUB 1010
2450 CtRow = 11: CtText$ = "Initializing Playing Field...": GOSUB 1010
2460 RETURN
2500 ' PlayNibbles: main routine that controls game play
2510 FOR i = 1 TO 2
2520   SnLives(i) = 5: SnScore(i) = 0
2530 NEXT i
2540 SnColor(1) = Ct(1): SnColor(2) = Ct(2)
2550 FOR i = 0 TO 1999
2560   BodyR(i) = 0
2570 NEXT i
2580 LvWhat = STARTOVER
2590 GOSUB 3210
2600 Spd! = Dly!
2610 CurSpd! = Spd!
2620 SpText$ = "     Level" + STR$(CurLevel) + ",  Push Space"
2630 GOSUB 6310
2640 DO
2650   IF NumPlayers = 1 THEN SnRow(2) = 0
2660   Number = 1: NoNum = TRUE: PlayerDied = FALSE
2670   GOSUB 6510
2680   PLAY "T160O1>L20CDEDCDL10ECC"
2690   DO
2700     IF NoNum THEN GOSUB 4910
2710     TNext! = TIMER + CurSpd!
2720     WHILE TIMER < TNext!
2730     WEND
2740     K$ = INKEY$
2750     IF K$ <> "" THEN GOSUB 5210
2760     FOR a = 1 TO NumPlayers
2770       d = SnDir(a)
2780       IF d = 1 THEN SnRow(a) = SnRow(a) - 1
2790       IF d = 2 THEN SnRow(a) = SnRow(a) + 1
2800       IF d = 3 THEN SnCol(a) = SnCol(a) - 1
2810       IF d = 4 THEN SnCol(a) = SnCol(a) + 1
2820       IF NoNum = FALSE AND NumRow = (SnRow(a) + 1) \ 2 AND NumCol = SnCol(a) THEN GOSUB 5410
2830     NEXT a
2840     FOR a = 1 TO NumPlayers
2850       Idx = (SnRow(a) - 1) * 80 + SnCol(a)
2860       Hit = Ar(Idx)
2870       IF SnRow(1) = SnRow(2) AND SnCol(1) = SnCol(2) THEN Hit = 1
2880       IF Hit <> 0 THEN
2890         GOSUB 5710
2900       ELSE
2910         GOSUB 5810
2920       END IF
2930     NEXT a
2940   LOOP UNTIL PlayerDied
2950   CurSpd! = Spd!
2960   FOR a = 1 TO NumPlayers
2970     EsNum = a
2980     GOSUB 5110
2990     IF SnAlive(a) = FALSE THEN
3000       SnScore(a) = SnScore(a) - 10
3010       GOSUB 6510
3020       IF a = 1 THEN
3030         SpText$ = " Sammy Dies! Push Space! --->"
3040       ELSE
3050         SpText$ = " <---- Jake Dies! Push Space "
3060       END IF
3070       GOSUB 6310
3080     END IF
3090   NEXT a
3100   LvWhat = SAMELEVEL
3110   GOSUB 3210
3120 LOOP UNTIL SnLives(1) = 0 OR SnLives(2) = 0
3130 RETURN
3200 ' Level: LvWhat = STARTOVER, SAMELEVEL or NEXTLEVEL
3210 IF LvWhat = STARTOVER THEN CurLevel = 1
3220 IF LvWhat = NEXTLEVEL THEN CurLevel = CurLevel + 1
3230 FOR i = 1 TO 2
3240   SnHead(i) = 1: SnLen(i) = 2: SnAlive(i) = TRUE
3250 NEXT i
3260 IF LvWhat <> SAMELEVEL THEN
3270   GOSUB 3410
3280 END IF
3290 GOSUB 4010
3300 GOSUB 6910
3310 RETURN
3400 ' Walls: forget the old walls, build the border and this level's walls
3410 RFlag = 0
3420 FOR Wk = 1 TO NW
3430   RA = WrR1(Wk): RB = WrC1(Wk): RC = WrR2(Wk): RD = WrC2(Wk)
3440   RS = WrS(Wk): RK = WrK(Wk)
3450   GOSUB 4510
3460 NEXT Wk
3470 NW = 0
3480 RA = 3: RB = 1: RC = 3: RD = 80: GOSUB 4310
3490 RA = 46: RB = 1: RC = 46: RD = 80: GOSUB 4310
3500 RA = 4: RB = 1: RC = 45: RD = 1: GOSUB 4310
3510 RA = 4: RB = 80: RC = 45: RD = 80: GOSUB 4310
3520 SELECT CASE CurLevel
3530 CASE 1
3540   Wk = 0
3550 CASE 2
3560   RA = 24: RB = 20: RC = 24: RD = 60: GOSUB 4310
3570 CASE 3
3580   RA = 9: RB = 20: RC = 40: RD = 20: GOSUB 4310
3590   RA = 9: RB = 60: RC = 40: RD = 60: GOSUB 4310
3600 CASE 4
3610   RA = 4: RB = 20: RC = 28: RD = 20: GOSUB 4310
3620   RA = 21: RB = 60: RC = 45: RD = 60: GOSUB 4310
3630   RA = 35: RB = 2: RC = 35: RD = 40: GOSUB 4310
3640   RA = 14: RB = 41: RC = 14: RD = 79: GOSUB 4310
3650 CASE 5
3660   RA = 12: RB = 21: RC = 37: RD = 21: GOSUB 4310
3670   RA = 12: RB = 59: RC = 37: RD = 59: GOSUB 4310
3680   RA = 10: RB = 23: RC = 10: RD = 57: GOSUB 4310
3690   RA = 39: RB = 23: RC = 39: RD = 57: GOSUB 4310
3700 CASE 6
3710   FOR Wi = 10 TO 70 STEP 10
3720     RA = 4: RB = Wi: RC = 20: RD = Wi: GOSUB 4310
3730     RA = 29: RB = Wi: RC = 45: RD = Wi: GOSUB 4310
3740   NEXT Wi
3750 CASE 7
3760   RA = 4: RB = 40: RC = 45: RD = 40: RS = 2: RK = 0: GOSUB 4430
3770 CASE 8
3780   FOR Wi = 10 TO 70 STEP 20
3790     RA = 4: RB = Wi: RC = 36: RD = Wi: GOSUB 4310
3800   NEXT Wi
3810   FOR Wi = 20 TO 60 STEP 20
3820     RA = 13: RB = Wi: RC = 45: RD = Wi: GOSUB 4310
3830   NEXT Wi
3840 CASE 9
3850   RA = 6: RB = 6: RC = 43: RD = 6: RS = 1: RK = 1: GOSUB 4430
3860   RA = 6: RB = 34: RC = 43: RD = 34: RS = 1: RK = 1: GOSUB 4430
3870 CASE ELSE
3880   FOR Wc = 10 TO 70 STEP 20
3890     RA = 4: RB = Wc: RC = 45: RD = Wc: RS = 2: RK = 0: GOSUB 4430
3900   NEXT Wc
3910   FOR Wc = 20 TO 60 STEP 20
3920     RA = 5: RB = Wc: RC = 45: RD = Wc: RS = 2: RK = 0: GOSUB 4430
3930   NEXT Wc
3940 END SELECT
3950 RETURN
4000 ' Starts: where the snakes begin on this level
4010 SELECT CASE CurLevel
4020 CASE 1
4030   SnRow(1) = 24: SnRow(2) = 24: SnCol(1) = 50: SnCol(2) = 30
4040   SnDir(1) = 4: SnDir(2) = 3
4050 CASE 2
4060   SnRow(1) = 7: SnRow(2) = 42: SnCol(1) = 60: SnCol(2) = 20
4070   SnDir(1) = 3: SnDir(2) = 4
4080 CASE 3
4090   SnRow(1) = 24: SnRow(2) = 24: SnCol(1) = 50: SnCol(2) = 30
4100   SnDir(1) = 1: SnDir(2) = 2
4110 CASE 4
4120   SnRow(1) = 7: SnRow(2) = 42: SnCol(1) = 60: SnCol(2) = 20
4130   SnDir(1) = 3: SnDir(2) = 4
4140 CASE 5
4150   SnRow(1) = 24: SnRow(2) = 24: SnCol(1) = 50: SnCol(2) = 30
4160   SnDir(1) = 1: SnDir(2) = 2
4170 CASE 9
4180   SnRow(1) = 40: SnRow(2) = 15: SnCol(1) = 75: SnCol(2) = 5
4190   SnDir(1) = 1: SnDir(2) = 2
4200 CASE ELSE
4210   SnRow(1) = 7: SnRow(2) = 42: SnCol(1) = 65: SnCol(2) = 15
4220   SnDir(1) = 2: SnDir(2) = 1
4230 END SELECT
4240 RETURN
4300 ' WallRect: RA RB RC RD -- add a solid wall rectangle (rows RA-RC, columns RB-RD)
4310 RS = 0: RK = 0
4320 GOSUB 4430
4330 RETURN
4400 ' WallAdd: RA RB RC RD RS RK -- add a wall. RS = 0: a solid rectangle. Otherwise
4410 ' single points down rows RA, RA+RS ... RC, the column starting at RB and moving
4420 ' RK each time (RS = 2, RK = 0 is a dotted column; RS = 1, RK = 1 a diagonal).
4430 NW = NW + 1
4440 WrR1(NW) = RA: WrC1(NW) = RB: WrR2(NW) = RC: WrC2(NW) = RD
4450 WrS(NW) = RS: WrK(NW) = RK
4460 RFlag = 1
4470 GOSUB 4510
4480 RETURN
4500 ' FlagRect: RA RB RC RD RS RK RFlag -- mark a wall occupied (1) or free (0)
4510 IF RS = 0 THEN
4520   FOR Fr = RA TO RC
4530     FOR Fc = RB TO RD
4540       Ar((Fr - 1) * 80 + Fc) = RFlag
4550     NEXT Fc
4560   NEXT Fr
4570 ELSE
4580   Fc = RB
4590   FOR Fr = RA TO RC STEP RS
4600     Ar((Fr - 1) * 80 + Fc) = RFlag
4610     Fc = Fc + RK
4620   NEXT Fr
4630 END IF
4640 RETURN
4700 ' DrawRect: RA RB RC RD RS RK RCol -- draw a wall (see WallAdd)
4710 RX1 = (RB - 1) * 8
4720 IF RS = 0 THEN
4730   RX2 = RD * 8 - 1
4740   RY1 = 15 * ((RA - 1) \ 2) + 7 * (1 - (RA MOD 2))
4750   RY2 = 15 * ((RC - 1) \ 2) + 14 - 8 * (RC MOD 2)
4760   LINE (RX1, RY1)-(RX2, RY2), RCol, BF
4770 ELSE
4780   FOR Dr = RA TO RC STEP RS
4790     RY1 = 15 * ((Dr - 1) \ 2) + 7 * (1 - (Dr MOD 2))
4800     LINE (RX1, RY1)-(RX1 + 7, RY1 + 7 - (Dr MOD 2)), RCol, BF
4810     RX1 = RX1 + 8 * RK
4820   NEXT Dr
4830 END IF
4840 RETURN
4900 ' PlaceNumber: pick a free spot and draw the next number there
4910 DO
4920   NumRow = INT(RND * 43 + 3)
4930   NumCol = INT(RND * 78 + 2)
4940   SisRow = NumRow + (NumRow MOD 2) * 2 - 1
4950   Hit = Ar((NumRow - 1) * 80 + NumCol) + Ar((SisRow - 1) * 80 + NumCol)
4960 LOOP UNTIL Hit = 0
4970 NumRow = (NumRow + 1) \ 2
4980 NoNum = FALSE
4990 GOSUB 6110
5000 RETURN
5100 ' EraseSnake: EsNum -- erase a snake from the field
5110 FOR Eb = 0 TO SnLen(EsNum)
5120   Hd = (EsNum - 1) * 1000 + ((SnHead(EsNum) + MAXLEN - Eb) MOD MAXLEN)
5130   IF BodyR(Hd) <> 0 THEN
5140     SxR = BodyR(Hd): SxC = BodyC(Hd): SxCol = Bg
5150     GOSUB 1110
5160     BodyR(Hd) = 0
5170   END IF
5180 NEXT Eb
5190 RETURN
5200 ' HandleKey: K$ -- steer, or pause
5210 IF LEN(K$) = 2 THEN
5220   Kc = ASC(MID$(K$, 2, 1))
5230   IF Kc = 72 AND SnDir(1) <> 2 THEN SnDir(1) = 1
5240   IF Kc = 80 AND SnDir(1) <> 1 THEN SnDir(1) = 2
5250   IF Kc = 75 AND SnDir(1) <> 4 THEN SnDir(1) = 3
5260   IF Kc = 77 AND SnDir(1) <> 3 THEN SnDir(1) = 4
5270 ELSE
5280   U$ = UCASE$(K$)
5290   IF U$ = "W" AND SnDir(2) <> 2 THEN SnDir(2) = 1
5300   IF U$ = "S" AND SnDir(2) <> 1 THEN SnDir(2) = 2
5310   IF U$ = "A" AND SnDir(2) <> 4 THEN SnDir(2) = 3
5320   IF U$ = "D" AND SnDir(2) <> 3 THEN SnDir(2) = 4
5330   IF U$ = "P" THEN
5340     SpText$ = " Game Paused ... Push Space  "
5350     GOSUB 6310
5360   END IF
5370 END IF
5380 RETURN
5400 ' EatNumber: snake a has reached the number
5410 PLAY "MBO0L16>CCCE"
5420 IF SnLen(a) < MAXLEN - 30 THEN SnLen(a) = SnLen(a) + Number * 4
5430 SnScore(a) = SnScore(a) + Number
5440 GOSUB 6510
5450 Number = Number + 1
5460 GOSUB 6010
5470 NoNum = TRUE
5480 IF Number = 10 THEN
5490   EsNum = 1
5500   GOSUB 5110
5510   EsNum = 2
5520   GOSUB 5110
5530   LvWhat = NEXTLEVEL
5540   GOSUB 3210
5550   GOSUB 6510
5560   SpText$ = "     Level" + STR$(CurLevel) + ",  Push Space"
5570   GOSUB 6310
5580   IF NumPlayers = 1 THEN SnRow(2) = 0
5590   Number = 1
5600   IF Diff$ = "Y" THEN Spd! = Spd! - 0.005
5610   IF Spd! < 0 THEN Spd! = 0
5620   CurSpd! = Spd!
5630 END IF
5640 RETURN
5700 ' PlayerDies: snake a has hit something
5710 PLAY "MBO0L32EFGEFDC"
5720 GOSUB 6010
5730 NoNum = TRUE
5740 PlayerDied = TRUE
5750 SnAlive(a) = FALSE
5760 SnLives(a) = SnLives(a) - 1
5770 RETURN
5800 ' MoveSnake: advance snake a, erase its tail
5810 SnHead(a) = (SnHead(a) + 1) MOD MAXLEN
5820 Hd = (a - 1) * 1000 + SnHead(a)
5830 BodyR(Hd) = SnRow(a): BodyC(Hd) = SnCol(a)
5840 tail = (a - 1) * 1000 + ((SnHead(a) + MAXLEN - SnLen(a)) MOD MAXLEN)
5850 IF BodyR(tail) <> 0 THEN
5860   SxR = BodyR(tail): SxC = BodyC(tail): SxCol = Bg
5870   GOSUB 1110
5880   BodyR(tail) = 0
5890 END IF
5900 SxR = SnRow(a): SxC = SnCol(a): SxCol = SnColor(a)
5910 GOSUB 1110
5920 RETURN
6000 ' ClearNum: wipe the number's cell, if one is showing
6010 IF NoNum = FALSE THEN
6020   DgX = (NumCol - 1) * 8: DgY = (NumRow - 1) * 15
6030   LINE (DgX, DgY)-(DgX + 7, DgY + 14), Bg, BF
6040 END IF
6050 RETURN
6100 ' DrawDigit: draw Number at text cell NumRow, NumCol (seven segments)
6110 DgX = (NumCol - 1) * 8: DgY = (NumRow - 1) * 15
6120 DgM = DgMask(Number)
6130 DgC = Ct(1)
6140 IF (DgM AND 1) <> 0 THEN LINE (DgX + 1, DgY + 1)-(DgX + 6, DgY + 2), DgC, BF
6150 IF (DgM AND 2) <> 0 THEN LINE (DgX + 5, DgY + 1)-(DgX + 6, DgY + 7), DgC, BF
6160 IF (DgM AND 4) <> 0 THEN LINE (DgX + 5, DgY + 7)-(DgX + 6, DgY + 13), DgC, BF
6170 IF (DgM AND 8) <> 0 THEN LINE (DgX + 1, DgY + 12)-(DgX + 6, DgY + 13), DgC, BF
6180 IF (DgM AND 16) <> 0 THEN LINE (DgX + 1, DgY + 7)-(DgX + 2, DgY + 13), DgC, BF
6190 IF (DgM AND 32) <> 0 THEN LINE (DgX + 1, DgY + 1)-(DgX + 2, DgY + 7), DgC, BF
6200 IF (DgM AND 64) <> 0 THEN LINE (DgX + 1, DgY + 6)-(DgX + 6, DgY + 7), DgC, BF
6210 RETURN
6300 ' SpacePause: SpText$ -- message box, wait for the space bar
6310 COLOR Ct(5), Ct(6)
6320 CtRow = 11: CtText$ = "+-------------------------------+": GOSUB 1010
6330 CtRow = 12: CtText$ = "| " + LEFT$(SpText$ + SPACE$(29), 29) + " |": GOSUB 1010
6340 CtRow = 13: CtText$ = "+-------------------------------+": GOSUB 1010
6350 WHILE INKEY$ <> ""
6360 WEND
6370 Sk$ = ""
6380 WHILE Sk$ <> " "
6390   Sk$ = INKEY$
6400 WEND
6410 GOSUB 6910
6420 RETURN
6500 ' PrintScore: scores and lives on the top line
6510 COLOR 15, Bg
6520 IF NumPlayers = 2 THEN
6530   FmV = SnScore(2)
6540   GOSUB 6710
6550   LOCATE 1, 1
6560   PRINT FmT$ + "  Lives: " + MID$(STR$(SnLives(2)), 2) + "  <--JAKE";
6570 END IF
6580 FmV = SnScore(1)
6590 GOSUB 6710
6600 LOCATE 1, 49
6610 PRINT "SAMMY-->  Lives: " + MID$(STR$(SnLives(1)), 2) + "     " + FmT$;
6620 RETURN
6700 ' Format: FmV -> FmT$ like PRINT USING "#,###,#00"
6710 FmN$ = MID$(STR$(ABS(FmV)), 2)
6720 FmT$ = ""
6730 WHILE LEN(FmN$) > 3
6740   FmT$ = "," + RIGHT$(FmN$, 3) + FmT$
6750   FmN$ = LEFT$(FmN$, LEN(FmN$) - 3)
6760 WEND
6770 FmT$ = FmN$ + FmT$
6780 IF FmV < 0 THEN FmT$ = "-" + FmT$
6790 IF LEN(FmT$) < 7 THEN FmT$ = SPACE$(7 - LEN(FmT$)) + FmT$
6800 FmT$ = FmT$ + "00"
6810 RETURN
6900 ' RedrawAll: clear the screen, then walls, snakes, number and scores
6910 COLOR 15, Bg
6920 CLS
6930 RCol = Ct(3)
6940 FOR Rq = 1 TO NW
6950   RA = WrR1(Rq): RB = WrC1(Rq): RC = WrR2(Rq): RD = WrC2(Rq)
6960   RS = WrS(Rq): RK = WrK(Rq)
6970   GOSUB 4710
6980 NEXT Rq
6990 FOR Rj = 1 TO 2
7000   IF SnRow(Rj) <> 0 THEN
7010     FOR Rm = 0 TO SnLen(Rj)
7020       Hd = (Rj - 1) * 1000 + ((SnHead(Rj) + MAXLEN - Rm) MOD MAXLEN)
7030       IF BodyR(Hd) <> 0 THEN
7040         SxR = BodyR(Hd): SxC = BodyC(Hd): SxCol = SnColor(Rj)
7050         GOSUB 1110
7060       END IF
7070     NEXT Rm
7080   END IF
7090 NEXT Rj
7100 IF NoNum = FALSE THEN
7110   GOSUB 6110
7120 END IF
7130 GOSUB 6510
7140 RETURN
7200 ' StillWantsToPlay: SwAgain = TRUE for another game
7210 COLOR Ct(5), Ct(6)
7220 CtRow = 10: CtText$ = "+-------------------------------+": GOSUB 1010
7230 CtRow = 11: CtText$ = "|       G A M E   O V E R       |": GOSUB 1010
7240 CtRow = 12: CtText$ = "|                               |": GOSUB 1010
7250 CtRow = 13: CtText$ = "|      Play Again?   (Y/N)      |": GOSUB 1010
7260 CtRow = 14: CtText$ = "+-------------------------------+": GOSUB 1010
7270 WHILE INKEY$ <> ""
7280 WEND
7290 DO
7300   U$ = UCASE$(INKEY$)
7310 LOOP UNTIL U$ = "Y" OR U$ = "N"
7320 SwAgain = (U$ = "Y")
7330 RETURN

10 ' Q B a s i c   G O R I L L A S   --   V32BASIC edition
20 ' Copyright (C) IBM Corporation 1991   (original QBasic GORILLA.BAS)
30 '
40 ' Your mission is to hit your opponent with the exploding banana
50 ' by varying the angle and power of your throw, taking into account
60 ' wind speed, gravity, and the city skyline.
70 '
80 ' Run it with:   BASIC GORILLA.BAS
90 '
100 ' PORT NOTES
110 ' ----------
120 ' Adapted from the IBM QBasic sample for the V32DOS BASIC interpreter:
130 '  - Every SUB / FUNCTION is a GOSUB routine (index below). Parameters
140 '    and results travel in global variables named with the routine's
150 '    two letter prefix (CtRow, DsPlayer, PsResult ...). A GOSUB routine
160 '    must not be left with GOTO/RETURN from inside a FOR, DO, WHILE,
170 '    SELECT or block IF, so each one ends with a single RETURN.
180 '  - Written around four V32BASIC quirks (see GORILLA-PORT-NOTES.md): no ^
190 '    (t# * t# is used), DIM A(n) gives n..n (so DIM A(0 TO n)), loops are
200 '    WHILE/WEND or DO ... LOOP UNTIL only, and INSTR needs its start argument.
210 '  - No CONST, DECLARE, TYPE, DEF FN, DATA/READ, LINE INPUT, SLEEP,
220 '    BEEP, ON ERROR, DEF SEG/PEEK/POKE, CINT or LTRIM$.
230 '  - EGA (SCREEN 9) only: the CGA path, Scl() and CalcDelay are gone.
240 '    ScrWidth / ScrHeight below say how big that screen is.
250 '  - Rest waits in real seconds (TIMER), on a running schedule. RestScale! stretches or shrinks
260 '    every pause; set it to 0 to remove them.
270 '  - Still to be taught to the interpreter: SCREEN COLOR PALETTE PSET
280 '    POINT LINE (B, BF) CIRCLE (arcs, aspect) PAINT GET PUT PLAY.
290 '
300 ' ROUTINE INDEX
310 '   InitVars 800, Sprite 1100, Center 1300, Rest 1400
320 '   Intro 1500, SparklePause 1700, GetInputs 2000, GorillaIntro 2300
330 '   SetScreen 2900, DrawGorilla 3100, DoSun 3600, DrawBan 4000
340 '   MakeCityScape 4200, PlaceGorillas 5100, PlayGame 5300, DoShot 5900
350 '   GetNum 6300, PlotShot 6600, DoExplosion 7600, ExplodeGorilla 7800
360 '   VictoryDance 8100
370 '
380 DEFINT A-Z
390 ' Variables are looked up by a linear search, so the ones the banana
400 ' loop uses on every step are created first.
410 t# = 0: x# = 0: y# = 0: pointval = 0: LookX = 0: LookY = 0: direction = 0
420 OnScreen = 0: Impact = 0: ShotInSun = 0: NeedErase = 0: rot = 0: oldrot = 0
430 StartXPos = 0: StartYPos = 0: InitXVel# = 0: InitYVel# = 0: oldx# = 0: oldy# = 0
440 Wind = 0: gravity# = 9.8: ScrWidth = 640: ScrHeight = 350: SunHt = 39: SunHit = 0
450 RsT# = 0: RsNext# = 0: RsNow# = 0: RestScale! = 1: DbX# = 0: DbY# = 0: DbRot = 0: DbDraw = 0
460 '
470 ' Constants
480 TRUE = -1: FALSE = 0
490 BACKATTR = 0: OBJECTCOLOR = 1: WINDOWCOLOR = 14: SUNATTR = 3
500 SUNHAPPY = FALSE: SUNSHOCK = TRUE
510 RIGHTUP = 1: LEFTUP = 2: ARMSDOWN = 3
520 MaxHeight = 0: MaxCol = 80: GHeight = 25
530 '
540 ' Arrays. GorD/GorL/GorR/BanX hold GET pictures: size them for whatever
550 ' GET stores (one word per pixel needs 30*30+2 for a gorilla).
560 DIM GorillaX(1 TO 2), GorillaY(1 TO 2), TotalWins(1 TO 2)
570 DIM BCoorX(0 TO 30), BCoorY(0 TO 30)
580 DIM GorD(0 TO 1000), GorL(0 TO 1000), GorR(0 TO 1000)
590 DIM BanL(0 TO 100), BanR(0 TO 100), BanU(0 TO 100), BanD(0 TO 100)
600 '
610 GOSUB 800
620 GOSUB 1500
630 GOSUB 2000
640 GOSUB 2300
650 GOSUB 5300
660 LOCATE 11, 24
670 COLOR 5
680 PRINT "Would you like to play again?"
690 COLOR 7
700 AgainKey$ = ""
710 DO
720   AgainKey$ = LCASE$(INKEY$)
730 LOOP UNTIL (AgainKey$ = "y") OR (AgainKey$ = "n")
740 CLS
750 IF AgainKey$ = "y" THEN GOTO 630
760 END
770 '
800 ' InitVars: pi, screen size, and the four banana pictures
810 pi# = 4 * ATN(1)
820 ScrWidth = 640
830 ScrHeight = 350
840 GHeight = 25
850 SunHt = 39
860 SCREEN 9
870 SpRows$ = "....ee/...eee/..eee./..eee./..eee./...eee/....ee"
880 GOSUB 1100
890 GET (0, 0)-(5, 6), BanL
900 SpRows$ = "ee..../eee.../.eee../.eee../.eee../eee.../ee...."
910 GOSUB 1100
920 GET (0, 0)-(5, 6), BanR
930 SpRows$ = "..eeeee../.eeeeeee./eeeeeeeee/ee.....ee"
940 GOSUB 1100
950 GET (0, 0)-(8, 3), BanU
960 SpRows$ = "ee.....ee/eeeeeeeee/.eeeeeee./..eeeee.."
970 GOSUB 1100
980 GET (0, 0)-(8, 3), BanD
990 LINE (0, 0)-(9, 7), BACKATTR, BF
1000 RETURN
1010 '
1100 ' Sprite: draws the picture in SpRows$ at the top left corner. "e" is a
1110 ' banana (yellow) pixel, "/" starts a new row, anything else is clear.
1120 LINE (0, 0)-(9, 7), BACKATTR, BF
1130 SpX = 0
1140 SpY = 0
1150 FOR SpI = 1 TO LEN(SpRows$)
1160   SpC$ = MID$(SpRows$, SpI, 1)
1170   IF SpC$ = "/" THEN
1180     SpY = SpY + 1
1190     SpX = 0
1200   ELSE
1210     IF SpC$ = "e" THEN PSET (SpX, SpY), 14
1220     SpX = SpX + 1
1230   END IF
1240 NEXT SpI
1250 RETURN
1260 '
1300 ' Center: prints CtText$ centered on row CtRow
1310 CtCol = MaxCol \ 2 - (LEN(CtText$) + 1) \ 2
1320 IF CtCol < 1 THEN CtCol = 1
1330 LOCATE CtRow, CtCol
1340 PRINT CtText$;
1350 RETURN
1360 '
1400 ' Rest: pauses for RsT# seconds (times RestScale!)
1410 ' The waits are paced against a running schedule (RsNext#), not each on its own: TIMER ticks 60 times a
1411 ' second, so a wait of .005 s alone is nothing, but 200 of them add up to a second. A game that falls more
1412 ' than a tenth of a second behind the schedule (the interpreter is slower, or the player took a while)
1413 ' starts a new one: it does not try to catch up.
1415 RsNow# = TIMER
1420 IF RsNow# - RsNext# > .1 THEN RsNext# = RsNow#
1425 RsNext# = RsNext# + RsT# * RestScale!
1430 DO WHILE TIMER < RsNext#
1435 LOOP
1440 RETURN
1450 '
1500 ' Intro: displays the game introduction
1510 SCREEN 0
1520 COLOR 15, 0
1530 CLS
1540 CtRow = 4: CtText$ = "Q B a s i c    G O R I L L A S": GOSUB 1300
1550 COLOR 7
1560 CtRow = 6: CtText$ = "Copyright (C) IBM Corporation 1991": GOSUB 1300
1570 CtRow = 8: CtText$ = "Your mission is to hit your opponent with the exploding": GOSUB 1300
1580 CtRow = 9: CtText$ = "banana by varying the angle and power of your throw, taking": GOSUB 1300
1590 CtRow = 10: CtText$ = "into account wind speed, gravity, and the city skyline.": GOSUB 1300
1600 CtRow = 11: CtText$ = "The wind speed is shown by a directional arrow at the bottom": GOSUB 1300
1610 CtRow = 12: CtText$ = "of the playing field, its length relative to its strength.": GOSUB 1300
1620 CtRow = 24: CtText$ = "Press any key to continue": GOSUB 1300
1630 PLAY "MBT160O1L8CDEDCDL4ECC"
1640 GOSUB 1700
1650 RETURN
1660 '
1700 ' SparklePause: flashing border for the intro and game over screens
1710 COLOR 4, 0
1720 SkA$ = "*    *    *    *    *    *    *    *    *    *    *    *    *    *    *    *    *    "
1730 WHILE INKEY$ <> ""
1740 WEND
1750 WHILE INKEY$ = ""
1760   FOR SkA = 1 TO 5
1770     LOCATE 1, 1
1780     PRINT MID$(SkA$, SkA, 80);
1790     LOCATE 22, 1
1800     PRINT MID$(SkA$, 6 - SkA, 80);
1810     FOR SkB = 2 TO 21
1820       SkC = (SkA + SkB) MOD 5
1830       IF SkC = 1 THEN
1840         LOCATE SkB, 80
1850         PRINT "*";
1860         LOCATE 23 - SkB, 1
1870         PRINT "*";
1880       ELSE
1890         LOCATE SkB, 80
1900         PRINT " ";
1910         LOCATE 23 - SkB, 1
1920         PRINT " ";
1930       END IF
1940     NEXT SkB
1950   NEXT SkA
1960 WEND
1970 RETURN
1980 '
2000 ' GetInputs: player names, number of games, gravity
2010 COLOR 7, 0
2020 CLS
2030 LOCATE 8, 15
2040 INPUT "Name of Player 1 (Default = 'Player 1'): ", Player1$
2050 IF Player1$ = "" THEN Player1$ = "Player 1" ELSE Player1$ = LEFT$(Player1$, 10)
2060 LOCATE 10, 15
2070 INPUT "Name of Player 2 (Default = 'Player 2'): ", Player2$
2080 IF Player2$ = "" THEN Player2$ = "Player 2" ELSE Player2$ = LEFT$(Player2$, 10)
2090 DO
2100   LOCATE 12, 56: PRINT SPACE$(25);
2110   LOCATE 12, 13
2120   INPUT "Play to how many total points (Default = 3)"; GiGame$
2130   NumGames = VAL(LEFT$(GiGame$, 2))
2140 LOOP UNTIL NumGames > 0 AND LEN(GiGame$) < 3 OR LEN(GiGame$) = 0
2150 IF NumGames = 0 THEN NumGames = 3
2160 DO
2170   LOCATE 14, 53: PRINT SPACE$(28);
2180   LOCATE 14, 17
2190   INPUT "Gravity in Meters/Sec (Earth = 9.8)"; GiGrav$
2200   gravity# = VAL(GiGrav$)
2210 LOOP UNTIL gravity# > 0 OR LEN(GiGrav$) = 0
2220 IF gravity# = 0 THEN gravity# = 9.8
2230 RETURN
2240 '
2300 ' GorillaIntro: draws the gorillas once so GET can save their pictures,
2310 ' and optionally shows the title sequence
2320 LOCATE 16, 34: PRINT "--------------"
2330 LOCATE 18, 34: PRINT "V = View Intro"
2340 LOCATE 19, 34: PRINT "P = Play Game"
2350 LOCATE 21, 35: PRINT "Your Choice?"
2360 GrChar$ = ""
2370 WHILE GrChar$ = ""
2380   GrChar$ = INKEY$
2390 WEND
2400 GrX = 278
2410 GrY = 175
2420 SCREEN 9
2430 GOSUB 2900
2440 PALETTE OBJECTCOLOR, BackColor
2450 DgX = GrX: DgY = GrY: DgArms = ARMSDOWN: GOSUB 3100
2460 CLS
2470 DgX = GrX: DgY = GrY: DgArms = LEFTUP: GOSUB 3100
2480 CLS
2490 DgX = GrX: DgY = GrY: DgArms = RIGHTUP: GOSUB 3100
2500 CLS
2510 PALETTE OBJECTCOLOR, 46
2520 IF UCASE$(GrChar$) = "V" THEN
2530   CtRow = 2: CtText$ = "Q B A S I C   G O R I L L A S": GOSUB 1300
2540   CtRow = 5: CtText$ = "             STARRING:               ": GOSUB 1300
2550   CtRow = 7: CtText$ = Player1$ + " AND " + Player2$: GOSUB 1300
2560   PUT (GrX - 13, GrY), GorD, PSET
2570   PUT (GrX + 47, GrY), GorD, PSET
2580   RsT# = 1: GOSUB 1400
2590   PUT (GrX - 13, GrY), GorL, PSET
2600   PUT (GrX + 47, GrY), GorR, PSET
2610   PLAY "t120o1l16b9n0baan0bn0bn0baaan0b9n0baan0b"
2620   RsT# = .3: GOSUB 1400
2630   PUT (GrX - 13, GrY), GorR, PSET
2640   PUT (GrX + 47, GrY), GorL, PSET
2650   PLAY "o2l16e-9n0e-d-d-n0e-n0e-n0e-d-d-d-n0e-9n0e-d-d-n0e-"
2660   RsT# = .3: GOSUB 1400
2670   PUT (GrX - 13, GrY), GorL, PSET
2680   PUT (GrX + 47, GrY), GorR, PSET
2690   PLAY "o2l16g-9n0g-een0g-n0g-n0g-eeen0g-9n0g-een0g-"
2700   RsT# = .3: GOSUB 1400
2710   PUT (GrX - 13, GrY), GorR, PSET
2720   PUT (GrX + 47, GrY), GorL, PSET
2730   PLAY "o2l16b9n0baan0g-n0g-n0g-eeen0o1b9n0baan0b"
2740   RsT# = .3: GOSUB 1400
2750   FOR GrI = 1 TO 4
2760     PUT (GrX - 13, GrY), GorL, PSET
2770     PUT (GrX + 47, GrY), GorR, PSET
2780     PLAY "T160O0L32EFGEFDC"
2790     RsT# = .1: GOSUB 1400
2800     PUT (GrX - 13, GrY), GorR, PSET
2810     PUT (GrX + 47, GrY), GorL, PSET
2820     PLAY "T160O0L32EFGEFDC"
2830     RsT# = .1: GOSUB 1400
2840   NEXT GrI
2850 END IF
2860 RETURN
2870 '
2900 ' SetScreen: colours of the playing field (EGA palette numbers)
2910 ExplosionColor = 2
2920 BackColor = 1
2930 PALETTE 0, 1
2940 PALETTE 1, 46
2950 PALETTE 2, 44
2960 PALETTE 3, 54
2970 PALETTE 5, 7
2980 PALETTE 6, 4
2990 PALETTE 7, 3
3000 PALETTE 9, 63
3010 RETURN
3020 '
3100 ' DrawGorilla: draws a gorilla at (DgX, DgY) and saves its picture
3110 ' DgArms: RIGHTUP, LEFTUP or ARMSDOWN
3120 ' head
3130 LINE (DgX - 4, DgY)-(DgX + 3, DgY + 6), OBJECTCOLOR, BF
3140 LINE (DgX - 5, DgY + 2)-(DgX + 4, DgY + 4), OBJECTCOLOR, BF
3150 ' eyes/brow
3160 LINE (DgX - 3, DgY + 2)-(DgX + 2, DgY + 2), 0
3170 ' nose
3180 FOR DgI = -2 TO -1
3190   PSET (DgX + DgI, DgY + 4), 0
3200   PSET (DgX + DgI + 3, DgY + 4), 0
3210 NEXT DgI
3220 ' neck
3230 LINE (DgX - 3, DgY + 7)-(DgX + 2, DgY + 7), OBJECTCOLOR
3240 ' body
3250 LINE (DgX - 8, DgY + 8)-(DgX + 7, DgY + 14), OBJECTCOLOR, BF
3260 LINE (DgX - 6, DgY + 15)-(DgX + 5, DgY + 20), OBJECTCOLOR, BF
3270 ' legs
3280 FOR DgI = 0 TO 4
3290   CIRCLE (DgX + DgI, DgY + 25), 10, OBJECTCOLOR, 3 * pi# / 4, 9 * pi# / 8
3300   CIRCLE (DgX - 6 + DgI, DgY + 25), 10, OBJECTCOLOR, 15 * pi# / 8, pi# / 4
3310 NEXT DgI
3320 ' chest
3330 CIRCLE (DgX - 5, DgY + 10), 5, 0, 3 * pi# / 2, 0
3340 CIRCLE (DgX + 5, DgY + 10), 5, 0, pi#, 3 * pi# / 2
3350 ' arms
3360 FOR DgI = -5 TO -1
3370   SELECT CASE DgArms
3380     CASE RIGHTUP
3390       CIRCLE (DgX + DgI, DgY + 14), 9, OBJECTCOLOR, 3 * pi# / 4, 5 * pi# / 4
3400       CIRCLE (DgX + 5 + DgI, DgY + 4), 9, OBJECTCOLOR, 7 * pi# / 4, pi# / 4
3410     CASE LEFTUP
3420       CIRCLE (DgX + DgI, DgY + 4), 9, OBJECTCOLOR, 3 * pi# / 4, 5 * pi# / 4
3430       CIRCLE (DgX + 5 + DgI, DgY + 14), 9, OBJECTCOLOR, 7 * pi# / 4, pi# / 4
3440     CASE ARMSDOWN
3450       CIRCLE (DgX + DgI, DgY + 14), 9, OBJECTCOLOR, 3 * pi# / 4, 5 * pi# / 4
3460       CIRCLE (DgX + 5 + DgI, DgY + 14), 9, OBJECTCOLOR, 7 * pi# / 4, pi# / 4
3470   END SELECT
3480 NEXT DgI
3490 ' save the picture
3500 SELECT CASE DgArms
3510   CASE RIGHTUP
3520     GET (DgX - 15, DgY - 1)-(DgX + 14, DgY + 28), GorR
3530   CASE LEFTUP
3540     GET (DgX - 15, DgY - 1)-(DgX + 14, DgY + 28), GorL
3550   CASE ARMSDOWN
3560     GET (DgX - 15, DgY - 1)-(DgX + 14, DgY + 28), GorD
3570 END SELECT
3580 RETURN
3590 '
3600 ' DoSun: draws the sun at the top of the screen
3610 ' SnMouth: TRUE draws an "O" mouth, FALSE a smile
3620 SnX = ScrWidth \ 2
3630 SnY = 25
3640 ' clear old sun
3650 LINE (SnX - 22, SnY - 18)-(SnX + 22, SnY + 18), BACKATTR, BF
3660 ' body
3670 CIRCLE (SnX, SnY), 12, SUNATTR
3680 PAINT (SnX, SnY), SUNATTR
3690 ' rays
3700 LINE (SnX - 20, SnY)-(SnX + 20, SnY), SUNATTR
3710 LINE (SnX, SnY - 15)-(SnX, SnY + 15), SUNATTR
3720 LINE (SnX - 15, SnY - 10)-(SnX + 15, SnY + 10), SUNATTR
3730 LINE (SnX - 15, SnY + 10)-(SnX + 15, SnY - 10), SUNATTR
3740 LINE (SnX - 8, SnY - 13)-(SnX + 8, SnY + 13), SUNATTR
3750 LINE (SnX - 8, SnY + 13)-(SnX + 8, SnY - 13), SUNATTR
3760 LINE (SnX - 18, SnY - 5)-(SnX + 18, SnY + 5), SUNATTR
3770 LINE (SnX - 18, SnY + 5)-(SnX + 18, SnY - 5), SUNATTR
3780 ' mouth
3790 IF SnMouth THEN
3800   CIRCLE (SnX, SnY + 5), 3, 0
3810   PAINT (SnX, SnY + 5), 0, 0
3820 ELSE
3830   CIRCLE (SnX, SnY), 8, 0, (210 * pi# / 180), (330 * pi# / 180)
3840 END IF
3850 ' eyes
3860 CIRCLE (SnX - 3, SnY - 2), 1, 0
3870 CIRCLE (SnX + 3, SnY - 2), 1, 0
3880 PSET (SnX - 3, SnY - 2), 0
3890 PSET (SnX + 3, SnY - 2), 0
3900 RETURN
3910 '
4000 ' DrawBan: draws or erases the banana at (DbX#, DbY#)
4010 ' DbRot: rotation 0-3    DbDraw: TRUE draws, FALSE erases (XOR)
4020 SELECT CASE DbRot
4030   CASE 0
4040     IF DbDraw THEN PUT (DbX#, DbY#), BanL, PSET ELSE PUT (DbX#, DbY#), BanL, XOR
4050   CASE 1
4060     IF DbDraw THEN PUT (DbX#, DbY#), BanU, PSET ELSE PUT (DbX#, DbY#), BanU, XOR
4070   CASE 2
4080     IF DbDraw THEN PUT (DbX#, DbY#), BanD, PSET ELSE PUT (DbX#, DbY#), BanD, XOR
4090   CASE 3
4100     IF DbDraw THEN PUT (DbX#, DbY#), BanR, PSET ELSE PUT (DbX#, DbY#), BanR, XOR
4110 END SELECT
4120 RETURN
4130 '
4200 ' MakeCityScape: random skyline, windows and wind for a round
4210 McX = 2
4220 ' the sloping trend of the skyline; McNewHt is the next building height
4230 McSlope = INT(RND * 6) + 1
4240 SELECT CASE McSlope
4250   CASE 1
4260     McNewHt = 15
4270   CASE 2
4280     McNewHt = 130
4290   CASE 3 TO 5
4300     McNewHt = 15
4310   CASE 6
4320     McNewHt = 130
4330 END SELECT
4340 McBottom = ScrHeight - 15
4350 McHtInc = 10
4360 McDefW = 37
4370 McRandH = 120
4380 McWinW = 3
4390 McWinH = 6
4400 McWDifV = 15
4410 McWDifH = 10
4420 McCur = 1
4430 DO
4440   SELECT CASE McSlope
4450     CASE 1
4460       McNewHt = McNewHt + McHtInc
4470     CASE 2
4480       McNewHt = McNewHt - McHtInc
4490     CASE 3 TO 5
4500       IF McX > ScrWidth \ 2 THEN
4510         McNewHt = McNewHt - 2 * McHtInc
4520       ELSE
4530         McNewHt = McNewHt + 2 * McHtInc
4540       END IF
4550   END SELECT
4560   ' width of the building, kept on the screen
4570   McBW = INT(RND * McDefW) + 1 + McDefW
4580   IF McX + McBW > ScrWidth THEN McBW = ScrWidth - McX - 2
4590   ' height of the building, kept above the floor and below the gorillas
4600   McBH = INT(RND * McRandH) + 1 + McNewHt
4610   IF McBH < McHtInc THEN McBH = McHtInc
4620   IF McBottom - McBH <= MaxHeight + GHeight THEN McBH = MaxHeight + GHeight - 5
4630   BCoorX(McCur) = McX
4640   BCoorY(McCur) = McBottom - McBH
4650   McColor = INT(RND * 3) + 4
4660   ' outline first, then filled
4670   LINE (McX - 1, McBottom + 1)-(McX + McBW + 1, McBottom - McBH - 1), BACKATTR, B
4680   LINE (McX, McBottom)-(McX + McBW, McBottom - McBH), McColor, BF
4690   ' windows
4700   McC = McX + 3
4710   DO
4720     FOR McI = McBH - 3 TO 7 STEP -McWDifV
4730       IF INT(RND * 4) = 0 THEN McWinC = 8 ELSE McWinC = WINDOWCOLOR
4740       LINE (McC, McBottom - McI)-(McC + McWinW, McBottom - McI + McWinH), McWinC, BF
4750     NEXT McI
4760     McC = McC + McWDifH
4770   LOOP UNTIL McC >= McX + McBW - 3
4780   McX = McX + McBW + 2
4790   McCur = McCur + 1
4800 LOOP UNTIL McX > ScrWidth - McHtInc
4810 LastBuilding = McCur - 1
4820 ' wind speed
4830 Wind = INT(RND * 10) + 1 - 5
4840 IF INT(RND * 3) = 0 THEN
4850   IF Wind > 0 THEN
4860     Wind = Wind + INT(RND * 10) + 1
4870   ELSE
4880     Wind = Wind - INT(RND * 10) - 1
4890   END IF
4900 END IF
4910 ' wind arrow
4920 IF Wind <> 0 THEN
4930   McLine = Wind * 3 * (ScrWidth \ 320)
4940   LINE (ScrWidth \ 2, ScrHeight - 5)-(ScrWidth \ 2 + McLine, ScrHeight - 5), ExplosionColor
4950   IF Wind > 0 THEN McArrow = -2 ELSE McArrow = 2
4960   LINE (ScrWidth / 2 + McLine, ScrHeight - 5)-(ScrWidth / 2 + McLine + McArrow, ScrHeight - 7), ExplosionColor
4970   LINE (ScrWidth / 2 + McLine, ScrHeight - 5)-(ScrWidth / 2 + McLine + McArrow, ScrHeight - 3), ExplosionColor
4980 END IF
4990 RETURN
5000 '
5100 ' PlaceGorillas: puts the gorillas on the 2nd or 3rd building from each edge
5110 PlXAdj = 14
5120 PlYAdj = 30
5130 FOR PlI = 1 TO 2
5140   IF PlI = 1 THEN PlB = INT(RND * 2) + 2 ELSE PlB = LastBuilding - INT(RND * 2) - 1
5150   PlW = BCoorX(PlB + 1) - BCoorX(PlB)
5160   GorillaX(PlI) = BCoorX(PlB) + PlW / 2 - PlXAdj
5170   GorillaY(PlI) = BCoorY(PlB) - PlYAdj
5180   PUT (GorillaX(PlI), GorillaY(PlI)), GorD, PSET
5190 NEXT PlI
5200 RETURN
5210 '
5300 ' PlayGame: main game loop for NumGames rounds
5310 TotalWins(1) = 0
5320 TotalWins(2) = 0
5330 PyJ = 1
5340 FOR PyRound = 1 TO NumGames
5350   CLS
5360   RANDOMIZE TIMER * 60
5370   GOSUB 4200
5380   GOSUB 5100
5390   SnMouth = SUNHAPPY: GOSUB 3600
5400   PyHit = FALSE
5410   WHILE PyHit = FALSE
5420     PyJ = 1 - PyJ
5430     LOCATE 1, 1
5440     PRINT Player1$
5450     LOCATE 1, MaxCol - 1 - LEN(Player2$)
5460     PRINT Player2$
5470     CtRow = 23
5480     CtText$ = MID$(STR$(TotalWins(1)), 2) + ">Score<" + MID$(STR$(TotalWins(2)), 2)
5490     GOSUB 1300
5500     PyTosser = PyJ + 1
5510     ' plot the shot; DsResult is TRUE if a gorilla got hit and DsPlayer
5520     ' comes back as the winner
5530     DsPlayer = PyTosser
5540     DsX = GorillaX(PyTosser)
5550     DsY = GorillaY(PyTosser)
5560     GOSUB 5900
5570     PyHit = DsResult
5580     PyTosser = DsPlayer
5590     ' reset the sun, if it got hit
5600     IF SunHit THEN
5610       SnMouth = SUNHAPPY: GOSUB 3600
5620     END IF
5630     ' the winner scores (DoShot already swapped a self hit)
5640     IF PyHit = TRUE THEN TotalWins(PyTosser) = TotalWins(PyTosser) + 1
5650   WEND
5660   RsT# = 1: GOSUB 1400
5670 NEXT PyRound
5680 SCREEN 0
5690 COLOR 7, 0
5700 CLS
5710 CtRow = 8: CtText$ = "GAME OVER!": GOSUB 1300
5720 CtRow = 10: CtText$ = "Score:": GOSUB 1300
5730 LOCATE 11, 30: PRINT Player1$; TAB(50); TotalWins(1)
5740 LOCATE 12, 30: PRINT Player2$; TAB(50); TotalWins(2)
5750 CtRow = 24: CtText$ = "Press any key to continue": GOSUB 1300
5760 GOSUB 1700
5770 COLOR 7, 0
5780 CLS
5790 RETURN
5800 '
5900 ' DoShot: asks for angle and velocity, plots the shot
5910 ' in:  DsPlayer, DsX, DsY       out: DsResult (TRUE if a gorilla was hit)
5920 ' DsPlayer comes back as the winner when a gorilla was hit
5930 IF DsPlayer = 1 THEN
5940   DsCol = 1
5950 ELSE
5960   DsCol = 66
5970 END IF
5980 LOCATE 2, DsCol
5990 PRINT "Angle:";
6000 GnRow = 2: GnCol = DsCol + 7: GOSUB 6300
6010 DsAngle# = GnResult#
6020 LOCATE 3, DsCol
6030 PRINT "Velocity:";
6040 GnRow = 3: GnCol = DsCol + 10: GOSUB 6300
6050 DsVelocity = GnResult#
6060 IF DsPlayer = 2 THEN DsAngle# = 180 - DsAngle#
6070 ' erase input
6080 FOR DsI = 1 TO 4
6090   LOCATE DsI, 1
6100   PRINT SPACE$(30);
6110   LOCATE DsI, 50
6120   PRINT SPACE$(30);
6130 NEXT DsI
6140 SunHit = FALSE
6150 PsX = DsX: PsY = DsY: PsAngle# = DsAngle#: PsVel = DsVelocity: PsPlayer = DsPlayer
6160 GOSUB 6600
6170 IF PsResult = 0 THEN
6180   DsResult = FALSE
6190 ELSE
6200   DsResult = TRUE
6210   IF PsResult = DsPlayer THEN DsPlayer = 3 - DsPlayer
6220   VdPlayer = DsPlayer: GOSUB 8100
6230 END IF
6240 RETURN
6250 '
6300 ' GetNum: gets a valid number (0-360) from the keyboard, echoed at
6310 ' row GnRow, column GnCol         out: GnResult#
6320 GnText$ = ""
6330 GnDone = FALSE
6340 WHILE INKEY$ <> ""
6350 WEND
6360 WHILE NOT GnDone
6370   LOCATE GnRow, GnCol
6380   PRINT GnText$; CHR$(95); "    ";
6390   GnKey$ = INKEY$
6400   SELECT CASE GnKey$
6410     CASE "0" TO "9"
6420       GnText$ = GnText$ + GnKey$
6430     CASE "."
6440       IF INSTR(1, GnText$, ".") = 0 THEN GnText$ = GnText$ + GnKey$
6450     CASE CHR$(13)
6460       IF VAL(GnText$) > 360 THEN
6470         GnText$ = ""
6480       ELSE
6490         GnDone = TRUE
6500       END IF
6510     CASE CHR$(8)
6520       IF LEN(GnText$) > 0 THEN GnText$ = LEFT$(GnText$, LEN(GnText$) - 1)
6530   END SELECT
6540 WEND
6550 LOCATE GnRow, GnCol
6560 PRINT GnText$; " ";
6570 GnResult# = VAL(GnText$)
6580 RETURN
6590 '
6600 ' PlotShot: plots the banana across the screen
6610 ' in:  PsX, PsY (thrower), PsAngle# (degrees), PsVel, PsPlayer
6620 ' out: PsResult = the gorilla hit (1 or 2), or 0
6630 ' Each step: erase the old banana, move it, look for something in its way
6640 ' (POINT), then draw it again. No comments inside the loop, it is hot.
6650 PsAngle# = PsAngle# / 180 * pi#
6660 InitXVel# = COS(PsAngle#) * PsVel
6670 InitYVel# = SIN(PsAngle#) * PsVel
6680 oldx# = PsX
6690 oldy# = PsY
6700 ' gorilla toss
6710 IF PsPlayer = 1 THEN
6720   PUT (PsX, PsY), GorL, PSET
6730 ELSE
6740   PUT (PsX, PsY), GorR, PSET
6750 END IF
6760 PLAY "MBo0L32A-L64CL16BL64A+"
6770 RsT# = .1: GOSUB 1400
6780 PUT (PsX, PsY), GorD, PSET
6790 adjust = 4
6800 Impact = FALSE
6810 ShotInSun = FALSE
6820 OnScreen = TRUE
6830 PlayerHit = 0
6840 NeedErase = FALSE
6850 t# = 0
6860 x# = 0
6870 y# = 0
6880 pointval = 0
6890 rot = 0
6900 oldrot = 0
6910 StartXPos = PsX
6920 StartYPos = PsY - adjust - 3
6930 IF PsPlayer = 2 THEN
6940   StartXPos = StartXPos + 25
6950   direction = 4
6960 ELSE
6970   direction = -4
6980 END IF
6990 ' a shot that is too slow hits the thrower
7000 IF PsVel < 2 THEN
7010   x# = PsX
7020   y# = PsY
7030   pointval = OBJECTCOLOR
7040 END IF
7050 WHILE (NOT Impact) AND OnScreen
7060   RsT# = .02: GOSUB 1400
7070   IF NeedErase THEN
7080     NeedErase = FALSE
7090     DbX# = oldx#: DbY# = oldy#: DbRot = oldrot: DbDraw = FALSE: GOSUB 4000
7100   END IF
7110   x# = StartXPos + (InitXVel# * t#) + (.5 * (Wind / 5) * t# * t#)
7120   y# = StartYPos + ((-1 * (InitYVel# * t#)) + (.5 * gravity# * t# * t#)) * (ScrHeight / 350)
7130   IF (x# >= ScrWidth - 10) OR (x# <= 3) OR (y# >= ScrHeight - 3) THEN OnScreen = FALSE
7140   IF OnScreen AND y# > 0 THEN
7150     LookY = 0
7160     LookX = 8 * (2 - PsPlayer)
7170     DO
7180       pointval = POINT(x# + LookX, y# + LookY)
7190       IF pointval = 0 THEN
7200         Impact = FALSE
7210         IF ShotInSun = TRUE THEN
7220           IF ABS(ScrWidth \ 2 - x#) > 20 OR y# > SunHt THEN ShotInSun = FALSE
7230         END IF
7240       ELSEIF pointval = SUNATTR AND y# < SunHt THEN
7250         IF NOT SunHit THEN
7260           SnMouth = SUNSHOCK: GOSUB 3600
7270         END IF
7280         SunHit = TRUE
7290         ShotInSun = TRUE
7300       ELSE
7310         Impact = TRUE
7320       END IF
7330       LookX = LookX + direction
7340       LookY = LookY + 6
7350     LOOP UNTIL Impact OR LookX <> 4
7360     IF NOT ShotInSun AND NOT Impact THEN
7370       rot = INT(t# * 10 + .5) MOD 4
7380       DbX# = x#: DbY# = y#: DbRot = rot: DbDraw = TRUE: GOSUB 4000
7390       NeedErase = TRUE
7400     END IF
7410     oldx# = x#
7420     oldy# = y#
7430     oldrot = rot
7440   END IF
7450   t# = t# + .1
7460 WEND
7470 IF pointval <> OBJECTCOLOR AND Impact THEN
7480   DxX# = x# + adjust: DxY# = y# + adjust: GOSUB 7600
7490 ELSEIF pointval = OBJECTCOLOR THEN
7500   EgX# = x#: EgY# = y#: GOSUB 7800
7510   PlayerHit = EgResult
7520 END IF
7530 PsResult = PlayerHit
7540 RETURN
7550 '
7600 ' DoExplosion: explosion where a banana lands, at (DxX#, DxY#)
7610 PLAY "MBO0L32EFGEFDC"
7620 DxRadius = ScrHeight / 50
7630 DxInc# = .5
7640 FOR DxC# = 0 TO DxRadius STEP DxInc#
7650   CIRCLE (DxX#, DxY#), DxC#, ExplosionColor
7660 NEXT DxC#
7670 FOR DxC# = DxRadius TO 0 STEP -DxInc#
7680   CIRCLE (DxX#, DxY#), DxC#, BACKATTR
7690   RsT# = .005: GOSUB 1400
7700 NEXT DxC#
7710 RETURN
7720 '
7800 ' ExplodeGorilla: explosion when a gorilla is hit at (EgX#, EgY#)
7810 ' out: EgResult = the gorilla that was hit
7820 EgYAdj = 12
7830 EgXAdj = 5
7840 EgSclX# = ScrWidth / 320
7850 EgSclY# = ScrHeight / 200
7860 IF EgX# < ScrWidth / 2 THEN EgResult = 1 ELSE EgResult = 2
7870 EgCX# = GorillaX(EgResult) + 3.5 * EgSclX# + EgXAdj
7880 EgCY1# = GorillaY(EgResult) + 7 * EgSclY# + EgYAdj
7890 EgCY2# = GorillaY(EgResult) + EgYAdj
7900 EgLX1# = GorillaX(EgResult) + 7 * EgSclX#
7910 EgLX2# = GorillaX(EgResult)
7920 EgLY# = GorillaY(EgResult) + 9 * EgSclY#
7930 PLAY "MBO0L16EFGEFDC"
7940 FOR EgI = 1 TO 8 * EgSclX#
7950   CIRCLE (EgCX#, EgCY1#), EgI, ExplosionColor, , , -1.57
7960   LINE (EgLX1#, EgLY# - EgI)-(EgLX2#, EgLY# - EgI), ExplosionColor
7970 NEXT EgI
7980 FOR EgI = 1 TO 16 * EgSclX#
7990   IF EgI < (8 * EgSclX#) THEN CIRCLE (EgCX#, EgCY1#), (8 * EgSclX# + 1) - EgI, BACKATTR, , , -1.57
8000   CIRCLE (EgCX#, EgCY2#), EgI, EgI MOD 2 + 1, , , -1.57
8010 NEXT EgI
8020 FOR EgI = 24 * EgSclX# TO 1 STEP -1
8030   CIRCLE (EgCX#, EgCY2#), EgI, BACKATTR, , , -1.57
8040 NEXT EgI
8050 RETURN
8060 '
8100 ' VictoryDance: the winning gorilla (VdPlayer) dances
8110 FOR VdI = 1 TO 4
8120   PUT (GorillaX(VdPlayer), GorillaY(VdPlayer)), GorL, PSET
8130   PLAY "MFO0L32EFGEFDC"
8140   RsT# = .2: GOSUB 1400
8150   PUT (GorillaX(VdPlayer), GorillaY(VdPlayer)), GorR, PSET
8160   PLAY "MFO0L32EFGEFDC"
8170   RsT# = .2: GOSUB 1400
8180 NEXT VdI
8190 RETURN

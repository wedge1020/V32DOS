10 REM V32BASIC features of 20261213: each page ends with SLEEP (a key goes on)
20 PRINT "page 1: functions"
30 PRINT "[" + LTRIM$("   hi  ") + "][" + RTRIM$("  hi   ") + "][" + LTRIM$(RTRIM$("   ")) + "]"
40 PRINT HEX$(255); " "; HEX$(0); " "; HEX$(-1); " "; HEX$(4096); " "; HEX$(-65536); " "; HEX$(2.5)
50 PRINT OCT$(8); " "; OCT$(0); " "; OCT$(-1); " "; OCT$(64); " "; OCT$(100000)
60 PRINT CINT(2.5); CINT(3.5); CINT(-2.5); CINT(-3.5); CINT(2.51); CINT(-0.5); CINT(0.5)
70 PRINT CLNG(100000.4); CLNG(1.5); CLNG(-1.5); CLNG(7); CINT(32767)
80 A$ = "Hello World"
90 MID$(A$, 1, 1) = "J"
100 PRINT A$
110 MID$(A$, 7) = "Earth!!"
120 PRINT A$
130 MID$(A$, 2, 3) = "ab"
140 PRINT A$
150 DIM N$(3)
160 N$(2) = "abcdef"
170 MID$(N$(2), 5, 9) = "XYZ"
180 PRINT N$(2); LEN(N$(2))
190 PRINT "sleeping 1 second"
200 SLEEP 1
210 PRINT "press a key"
220 SLEEP
230 CLS
240 PRINT "page 2: DATA READ RESTORE"
250 DATA 10, 20.5, "hello, world", unquoted text , -7
260 DATA 1E2,,  "q" ' a comment, not data
270 DATA ,
280 READ A, B, S$, U$, C
290 PRINT A; B; "["; S$; "]["; U$; "]"; C
300 READ D, E, F$
310 PRINT D; E; "["; F$; "]"
320 READ G$, H$
330 PRINT "["; G$; "]["; H$; "]"
340 RESTORE
350 READ X, Y: PRINT X; Y
360 DIM T$(2), N%(2)
370 RESTORE 2000
380 READ T$(1), N%(2), T$(0)
390 PRINT T$(1); N%(2); T$(0)
400 RESTORE 270
410 READ Z$: PRINT "["; Z$; "]"
420 PRINT "end of page 2"
430 SLEEP
440 CLS
450 PRINT "page 3: LINE INPUT, INPUT$"
460 LINE INPUT "Say something: "; L$
470 PRINT "got ["; L$; "]"
480 LINE INPUT M$
490 PRINT "three keys, none shown: ";
500 K$ = INPUT$(3)
510 PRINT : PRINT "keys ["; K$; "]"; ASC(K$); LEN(M$)
520 PRINT "end of page 3"
525 SLEEP
530 CLS
540 PRINT "page 4: CONST"
550 CONST PI = 3.5, N = 10
560 CONST NAME$ = "V32", GREET = "hello " + NAME$
570 PRINT PI; N; NAME$; "|"; GREET
580 PRINT N * 2; PI * 2
590 PRINT "end of page 4"
595 SLEEP
599 END
2000 DATA first, 12.4, "last one"

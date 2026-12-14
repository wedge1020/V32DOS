10 REM sequential files on V32DOS (RAM: and the current drive)
20 PRINT "file I/O: write"
30 OPEN "ram:\t1.txt" FOR OUTPUT AS #1
40 PRINT #1, "first line"
50 PRINT #1, "numbers:"; 1; 2.5; -3
60 PRINT #1, "a", "b"
70 WRITE #1, "quoted", 42, -1.5, "x,y"
80 PRINT #1,
90 PRINT #1, "last";
100 PRINT #1, " part"
110 CLOSE #1
120 REM read it back as lines
130 OPEN "ram:\t1.txt" FOR INPUT AS #2
140 N = 0
150 WHILE NOT EOF(2)
160   LINE INPUT #2, L$
170   N = N + 1
180   PRINT N; "["; L$; "]"
190 WEND
200 CLOSE 2
210 PRINT "eof reached, lines:"; N
220 REM append, then read fields
230 OPEN "ram:\t1.txt" FOR APPEND AS 3
240 WRITE #3, "more", 7
250 CLOSE
260 OPEN "ram:\t2.txt" FOR OUTPUT AS #1
270 WRITE #1, "abc", 12, "d e", 3.25
280 WRITE #1, "second", 99, "", 0
290 CLOSE #1
300 OPEN "ram:\t2.txt" FOR INPUT AS #1
310 INPUT #1, A$, B, C$, D
320 PRINT "["; A$; "]"; B; "["; C$; "]"; D
330 INPUT #1, A$, B, C$, D
340 PRINT "["; A$; "]"; B; "["; C$; "]"; D; EOF(1)
350 CLOSE #1
360 PRINT "end of file I/O: write"
370 SLEEP
380 CLS
390 PRINT "file I/O: more"
400 OPEN "ram:\t1.txt" FOR INPUT AS #1
410 OPEN "lines.txt" FOR INPUT AS #2
420 PRINT INPUT$(5, #1); "|"; INPUT$(3, 1)
430 LINE INPUT #2, X$: PRINT X$
440 INPUT #2, A$, B$
450 PRINT "["; A$; "]["; B$; "]"
460 INPUT #2, A$, B, C
470 PRINT "["; A$; "]"; B; C
480 LINE INPUT #2, X$: PRINT "["; X$; "]"
490 PRINT "eof2:"; EOF(2)
500 CLOSE
510 REM several files at once
520 FOR I = 1 TO 4
530   F$ = "ram:\f" + LTRIM$(STR$(I))
540   OPEN F$ FOR OUTPUT AS #I
550 NEXT I
560 FOR I = 1 TO 4: PRINT #I, "file"; I: NEXT I
570 FOR I = 4 TO 1 STEP -1: CLOSE #I: NEXT I
580 FOR I = 1 TO 4
590   OPEN "ram:\f" + LTRIM$(STR$(I)) FOR INPUT AS #I
600 NEXT I
610 FOR I = 1 TO 4: LINE INPUT #I, X$: PRINT X$; "/"; : NEXT I
620 PRINT
630 OPEN "mem:\fileio.out" FOR OUTPUT AS #5
640 PRINT #5, "written on the card"; TAB(30); "tab"
650 PRINT #5, "x", "y"
660 REM the files are closed when the program ends
670 PRINT "end of file I/O: more"
680 END

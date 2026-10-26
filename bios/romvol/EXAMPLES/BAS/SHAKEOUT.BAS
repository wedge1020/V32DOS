10 REM SHAKEOUT.BAS -- Phase 1 shakeout for the V32DOS BASIC
20 REM interpreter: every construct once. Any FAIL line is a bug.
30 DEFINT I-K
40 DIM N(1 TO 5)
50 FOR I = 1 TO 5
60   N(I) = I * I
70 NEXT I
80 PRINT "squares:"; N(1); N(2); N(3); N(4); N(5)
90 IF N(3) = 9 THEN PRINT "if: ok" ELSE PRINT "if: FAIL"
100 SWAP N(1), N(5)
110 IF N(1) = 25 AND N(5) = 1 THEN PRINT "array swap: ok" ELSE PRINT "array swap: FAIL"
120 A = 1.25: B = 2.75
130 SWAP A, B
140 IF A = 2.75 AND B = 1.25 THEN PRINT "float swap: ok" ELSE PRINT "float swap: FAIL"
150 S1$ = "left": S2$ = "right"
160 SWAP S1$, S2$
170 IF S1$ = "right" AND S2$ = "left" THEN PRINT "string swap: ok" ELSE PRINT "string swap: FAIL"
180 C$ = S1$ + "-" + S2$
190 PRINT "concat: "; C$; " len: "; LEN(C$)
200 PRINT "mid/left/right: "; MID$("abcdefgh", 3, 4); " "; LEFT$("abcdef", 2); " "; RIGHT$("abcdef", 2)
210 PRINT "chr/asc/val: "; CHR$(65); ASC("A"); " "; VAL("42.5")
220 PRINT "arith: "; 17 \ 5; " "; 17 MOD 5; " "; 2 ^ 10
230 PRINT "logic: "; 3 > 2; 2 > 3; NOT 0; 5 AND 3; 5 OR 2
240 IF "apple" < "banana" THEN PRINT "string compare: ok"
250 M(3) = 7
260 PRINT "auto-dim: "; M(3)
270 FOR K = 1 TO 7
280   SELECT CASE K
290   CASE 1, 3
300     PRINT "select low:"; K
310   CASE 5 TO 7
320     PRINT "select high:"; K
330   CASE IS > 3
340     PRINT "select mid:"; K
350   CASE ELSE
360     PRINT "select other:"; K
370   END SELECT
380 NEXT K
390 W = 3
400 WHILE W > 0
410   PRINT "while:"; W
420   W = W - 1
430 WEND
440 D = 0
450 DO
460   D = D + 1
470   IF D = 3 THEN EXIT DO
480 LOOP UNTIL D >= 10
490 IF D = 3 THEN PRINT "exit do: ok" ELSE PRINT "exit do: FAIL"
500 RANDOMIZE TIMER
510 PRINT "rnd: "; RND; RND
520 GOSUB 900
530 PRINT "after gosub: ok"
540 PRINT "zones:"; 1, 2, 3
550 PRINT "press keys -- ESC quits"
560 K$ = INKEY$
570 IF K$ = "" THEN GOTO 560
580 IF LEN(K$) = 2 THEN PRINT "ext code: "; ASC(MID$(K$, 2, 1)) ELSE PRINT "char: "; K$; " code: "; ASC(K$)
590 IF K$ = CHR$(27) THEN END
600 GOTO 560
900 PRINT "in sub"
910 RETURN

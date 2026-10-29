10 REM TOKC2.BAS -- token cache checks, part 2
20 DEFINT I-N
100 FOR I = 1 TO 5
110   IF I = 1 THEN
120     PRINT "block one"
130   ELSEIF I = 2 THEN
140     PRINT "block two"
150   ELSEIF I < 5 THEN
160     PRINT "block lt5:"; I
170   ELSE
180     PRINT "block else"
190   END IF
200   SELECT CASE I
210     CASE 1, 2: PRINT "sel 1-2"
220     CASE 3 TO 4: PRINT "sel 3-4"
230     CASE ELSE: PRINT "sel other"
240   END SELECT
250 NEXT I
260 K = 0
270 DO WHILE K < 3
280   K = K + 1: PRINT "do"; K;
290 LOOP
300 PRINT
310 WHILE K > 0: K = K - 1: PRINT "wh"; K;: WEND
320 PRINT
330 FOR I = 1 TO 3: GOSUB 400: NEXT I
340 LONGNAMEVAR$ = "say ""hi"" there": ? LONGNAMEVAR$; LEN(LONGNAMEVAR$)
350 pRiNt "mixed case": prInT UCASE$("abc") + LCASE$("DEF")   ' trailing comment
360 FOR I = 1 TO 3: IF I = 2 THEN PRINT "two" ELSE PRINT "not two"
370 NEXT I
380 GOTO 500
400 PRINT "sub"; I;: RETURN
500 FOR I = 1 TO 3
510   X = I * 2: IF X = 4 THEN GOTO 530
520   PRINT "x"; X;
530 NEXT I
540 PRINT
550 FOR I = 1 TO 2: PRINT "loop"; I: NEXT I
552 FOR I = 1 TO 2: FOR J = 1 TO 3: C(J) = C(J) + I * J: NEXT J, I
554 PRINT "c:"; C(1); C(2); C(3); "n:"; N%
556 DIM B(3): B(2) = 7: SWAP B(2), C(1): PRINT "b:"; B(1); B(2); C(1)
560 PRINT "now an error": PRINT "unterminated
570 PRINT "not reached"

10 REM TOKC3.BAS -- IF ... FOR ... NEXT ... ELSE on one line, and lines of more than 96 tokens
20 DEFINT I-N
30 FOR I = 1 TO 3
40   IF I = 2 THEN FOR J = 1 TO 2: PRINT "j"; J;: NEXT J: PRINT "end" ELSE PRINT "else"; I
50 NEXT I
60 FOR I = 1 TO 2
70   IF I = 1 THEN FOR J = 1 TO 2: PRINT "k"; J;: NEXT J: PRINT "done"
80 NEXT I
90 IF 1 = 1 THEN FOR J = 1 TO 2: PRINT "m"; J;: NEXT J: PRINT ELSE PRINT "never"
100 PRINT "after"
110 X = 1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1+1: PRINT "sum:"; X
120 PRINT "last"

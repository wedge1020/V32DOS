10 REM TOKC1.BAS -- token cache checks, part 1: single line IF/ELSE, run many times
20 DEFINT I-N
30 FOR I = 1 TO 6
40   IF I MOD 2 = 0 THEN PRINT "even"; I ELSE PRINT "odd"; I
50   IF I > 3 THEN IF I = 5 THEN PRINT "five" ELSE PRINT "big" ELSE PRINT "small"
60 NEXT I
70 FOR I = 1 TO 4
80   IF I = 2 THEN PRINT "two": PRINT "again" ELSE PRINT "no"; I
90 NEXT I

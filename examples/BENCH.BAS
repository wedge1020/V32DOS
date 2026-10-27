10 REM BENCH.BAS -- profiling workload: integer loops, floats, arrays, strings
20 DEFINT I-N
30 N = 1500
40 DIM P(N)
50 CNT = 0
60 FOR I = 2 TO N
70   IF P(I) = 0 THEN CNT = CNT + 1: FOR J = I + I TO N STEP I: P(J) = 1: NEXT J
80 NEXT I
90 PRINT "primes:"; CNT
100 X = 0
110 FOR I = 1 TO 3000
120   X = X + SQR(I) * 1.5 - I / 7
130 NEXT I
140 PRINT "float:"; INT(X)
150 DIM A(120)
160 FOR I = 1 TO 120: A(I) = (I * 37) MOD 101: NEXT I
170 FOR I = 1 TO 119
180   FOR J = 1 TO 120 - I
190     IF A(J) > A(J + 1) THEN SWAP A(J), A(J + 1)
200   NEXT J
210 NEXT I
220 PRINT "sorted:"; A(1); A(60); A(120)
230 S$ = ""
240 FOR I = 1 TO 150: S$ = S$ + CHR$(65 + I MOD 26): NEXT I
250 T = 0
260 FOR I = 1 TO LEN(S$): T = T + ASC(MID$(S$, I, 1)): NEXT I
270 PRINT "strings:"; T
280 PRINT "done"

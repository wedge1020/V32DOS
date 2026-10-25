@echo off
rem more redirection: sort, more, NUL, ERRORLEVEL, chained pipes
type ram:\r.txt
echo -- sort
sort /R ram:\r.txt
type ram:\r.txt | sort | more
echo -- nul and errors
dir nosuchfile.zzz > nul
echo error=%ERRORLEVEL%
if errorlevel 1 echo nonzero
find "zzz" < ram:\r.txt
echo find says %ERRORLEVEL%
echo -- chained
type ram:\r.txt | find "i" | sort /R
del ram:\r.txt

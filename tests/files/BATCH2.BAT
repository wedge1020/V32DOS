@echo off
rem redirection and pipes
echo first > ram:\r.txt
echo second >> ram:\r.txt
echo third>>ram:\r.txt
type ram:\r.txt
echo -- find
type ram:\r.txt | find "ir"
find /N "d" ram:\r.txt
find /C "t" < ram:\r.txt

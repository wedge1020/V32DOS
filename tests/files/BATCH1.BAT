@echo off
rem the batch features: parameters, SHIFT, FOR, CALL :label, %ERRORLEVEL%
echo args: %1 %2 %3
shift
echo shifted: %1 %2 all: %*
for %%i in (a b c) do echo item %%i
for %%f in (*.asm *.bas) do echo file %%f
for %%x in (1,2;3) do if %%x==2 echo found two
call :sub one two
echo back from sub, errorlevel=%ERRORLEVEL%
call :sub
goto :eof
:sub
echo in sub: %1 %2
if "%1"=="" goto :eof
shift
echo then: %1
goto :eof

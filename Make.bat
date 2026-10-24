@echo off
REM Make.bat -- build the V32DOS cartridge without make:  v32cc -> v32as -> packrom.
REM needs v32cc, v32as, packrom, wav2vircon in the PATH; V32CXX_LIBC names v32cxx's libc directory
REM (for <v32libc.c>). The ROM packing step (tools\mkrom.sh) is a shell script: here it is spelled out.

for %%T in (v32cc v32as packrom wav2vircon) do (
    where %%T >nul 2>nul
    if errorlevel 1 (
        echo ERROR: %%T is needed to build, but was not found in PATH
        goto :failed
    )
)
if "%V32CXX_LIBC%"=="" set V32CXX_LIBC=..\v32cxx\libc
if not exist "%V32CXX_LIBC%\v32libc.c" (
    echo ERROR: v32libc.c not found: set V32CXX_LIBC to v32cxx's libc directory
    goto :failed
)

if not exist bin mkdir bin
if not exist obj mkdir obj

echo.
echo Compile the C code
echo --------------------------
v32cc --null 0 -I . -I "%V32CXX_LIBC%" -g --rom-xml obj\v32dos.xml -o obj\v32dos.asm v32dos.c || goto :failed

echo.
echo Assemble the ASM code
echo --------------------------
pushd obj
v32as -g --map v32dos.asm.debug -o v32dos.vbin v32dos.asm || (popd & goto :failed)
popd

echo.
echo Convert the WAV sounds
echo --------------------------
wav2vircon assets\tone.wav -o obj\tone.vsnd || goto :failed

echo.
echo Pack the ROM
echo --------------------------
REM v32cc names the sound by its source path; packrom wants the converted file beside the definition
powershell -NoProfile -Command "(Get-Content obj\v32dos.xml) -replace 'assets/tone.wav','tone.vsnd' | Set-Content obj\v32dos.pack.xml" || goto :failed
packrom obj\v32dos.pack.xml -o bin\v32dos.v32 || goto :failed
goto :succeeded

:failed
echo.
echo BUILD FAILED
exit /b 1

:succeeded
echo.
echo BUILD SUCCESSFUL

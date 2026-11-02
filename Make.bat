@echo off
REM Make.bat -- build the V32DOS cartridge without make:  v32cc -> v32as -> packrom.
REM needs v32cc, v32as, packrom, wav2vircon in the PATH. The ROM packing step (tools\mkrom.sh) is a shell script: here it is spelled out.

for %%T in (v32cc v32as packrom wav2vircon) do (
    where %%T >nul 2>nul
    if errorlevel 1 (
        echo ERROR: %%T is needed to build, but was not found in PATH
        goto :failed
    )
)

if not exist bin mkdir bin
if not exist obj mkdir obj

echo.
echo Compile the C code
echo --------------------------
v32cc --null 0 --hosted -I . -g --rom-xml obj\V32DOS.xml -o obj\V32DOS.asm V32DOS.c || goto :failed

echo.
echo Assemble the ASM code
echo --------------------------
pushd obj
v32as -g --map V32DOS.asm.debug -o V32DOS.vbin V32DOS.asm || (popd & goto :failed)
popd

echo.
echo Convert the WAV sounds
echo --------------------------
wav2vircon assets\tone.wav -o obj\tone.vsnd || goto :failed

echo.
echo Pack the ROM
echo --------------------------
REM v32cc names the sound by its source path; packrom wants the converted file beside the definition
powershell -NoProfile -Command "(Get-Content obj\V32DOS.xml) -replace 'assets/tone.wav','tone.vsnd' | Set-Content obj\V32DOS.pack.xml" || goto :failed
packrom obj\V32DOS.pack.xml -o bin\V32DOS.v32 || goto :failed
goto :succeeded

:failed
echo.
echo BUILD FAILED
exit /b 1

:succeeded
echo.
echo BUILD SUCCESSFUL

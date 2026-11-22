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
v32cc --null 0 --hosted -I . -g --no-build-scripts -o obj\V32DOS.asm V32DOS.c || goto :failed

echo.
echo Assemble the ASM code
echo --------------------------
pushd obj
REM assets\resources.inc is the last source: its %%title, %%version and %%sound lines give --rom-xml the definition
v32as -g --map V32DOS.asm.debug --rom-xml V32DOS.xml -o V32DOS.vbin V32DOS.asm ..\assets\resources.inc || (popd & goto :failed)
popd

echo.
echo Convert the WAV sounds
echo --------------------------
wav2vircon assets\tone.wav -o obj\tone.vsnd || goto :failed
wav2vircon assets\hdd.wav -o obj\hdd.vsnd || goto :failed

echo.
echo Pack the ROM
echo --------------------------
REM v32as wrote the definition with the converted names (tone.vsnd, hdd.vsnd beside it): nothing to rewrite
packrom obj\V32DOS.xml -o bin\V32DOS.v32 || goto :failed
goto :succeeded

:failed
echo.
echo BUILD FAILED
exit /b 1

:succeeded
echo.
echo BUILD SUCCESSFUL

@echo off
REM Make.bat -- build V32BIOS (the BIOS alone):  v32c++ -> v32cc -b -> v32as -b -> packrom.
REM needs v32c++ (V32BIOS is C++), v32cc, v32as, png2vircon, wav2vircon, packrom in the PATH.

for %%T in (v32c++ v32cc v32as png2vircon wav2vircon packrom) do (
    where %%T >nul 2>nul
    if errorlevel 1 (
        echo ERROR: %%T is needed to build, but was not found in PATH
        goto :failed
    )
)

if not exist bin mkdir bin
if not exist obj mkdir obj

echo.
echo Transpile to Vircon32 C
echo --------------------------
v32c++ -b --no-build-scripts --no-signed-shift -o obj\V32BIOS.c V32BIOS.cpp || goto :failed

echo.
echo Compile the C code
echo --------------------------
v32cc -b --null 0 -g -o obj\V32BIOS.asm obj\V32BIOS.c || goto :failed

echo.
echo Assemble the ASM code
echo --------------------------
pushd obj
v32as -b -g --map V32BIOS.asm.debug -o V32BIOS.vbin V32BIOS.asm || (popd & goto :failed)
popd

echo.
echo Convert the PNG textures
echo --------------------------
png2vircon assets\BiosTexture.png -o obj\BiosTexture.vtex || goto :failed

echo.
echo Convert the WAV sounds
echo --------------------------
wav2vircon assets\BiosSound.wav -o obj\BiosSound.vsnd || goto :failed

echo.
echo Pack the ROM
echo --------------------------
packrom obj\V32BIOS.xml -o bin\V32BIOS.v32 || goto :failed
goto :succeeded

:failed
echo.
echo BUILD FAILED
exit /b 1

:succeeded
echo.
echo BUILD SUCCESSFUL
exit /b 0

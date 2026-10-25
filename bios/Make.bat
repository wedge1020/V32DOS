@echo off
REM Make.bat -- build V32BIOS (the BIOS alone):  v32cc -b -> v32as -b -> packrom.  (untested on Windows)
REM needs v32cc, v32as, png2vircon, wav2vircon, packrom in the PATH.

for %%T in (v32cc v32as png2vircon wav2vircon packrom) do (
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
v32cc -b --null 0 -g -I . --rom-xml obj\V32BIOS.xml -o obj\V32BIOS.asm V32BIOS.c || goto :failed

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
powershell -NoProfile -Command "(Get-Content obj/V32BIOS.xml) -replace 'assets/([^\"]*)\.png','$1.vtex' -replace 'assets/([^\"]*)\.wav','$1.vsnd' | Set-Content obj/V32BIOS.pack.xml" || goto :failed
packrom obj\V32BIOS.pack.xml -o bin\V32BIOS.v32 || goto :failed
goto :succeeded

:failed
echo.
echo BUILD FAILED
exit /b 1

:succeeded
echo.
echo BUILD SUCCESSFUL
exit /b 0

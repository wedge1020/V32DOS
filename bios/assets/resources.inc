; bios/assets/resources.inc -- the ROM definition of V32BIOS, read by v32as (--rom-xml writes obj/V32BIOS.xml from it).
; Keep it in step with V32BIOS.c's #title / #version / #texture / #sound (`make version` stamps %version).
%title   "V32BIOS"
%version 1.02
%texture "BiosTexture.png"
%sound   "BiosSound.wav"

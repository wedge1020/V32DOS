; assets/resources.inc -- the ROM definition of the V32DOS cartridge, read by v32as (--rom-xml writes obj/V32DOS.xml from it).
; The order is the sound numbering of V32DOS.c (#sound SND_TONE is 0, SND_HDD is 1); the paths are relative to this file.
; (v32as 20261109 and later; Make.sh, Make.bat and the Makefile name it as the last source of the v32as run.)
%title   "V32DOS"
%version 1.0
%sound "tone.wav"
%sound "hdd.wav"

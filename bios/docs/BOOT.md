# Boot devices and the proposed memory card boot layout

Today V32BIOS boots **CART:** (program ROM at 0x20000000, RAM zeroed, SP = BP = 0x003FFFFF). **MEM:** is a stub:
a card in the slot reports "no boot sector". This is the layout proposed for it. It is compatible with the
v32DOS disk (DFS) layout, which uses words 0-19 (signature `V32DOS DISK V1`), 20-21 (magic `V3DF` and
version) and 24+ (directory), and leaves words 22-23 reserved.

## Boot pointer (words 22-23)

| word | meaning |
|-----:|---------|
| 22 | word offset of the boot sector on the card; 0 = no boot sector |
| 23 | size of the boot sector in words (header + payload, at most 4096) |

## Boot sector

| word | meaning |
|-----:|---------|
| 0 | magic `V32B` (0x42323356) |
| 1 | version (1) |
| 2 | load address in RAM (at least 0x00001000, below the stack) |
| 3 | payload length in words |
| 4 | entry address |
| 5 | checksum: sum of the payload words |
| 6-7 | reserved |
| 8-39 | partition table: 4 entries of 8 words: type, first word, length in words, flags, 4 reserved |
| 40... | payload |

The BIOS copies the payload to the load address, checks the sum, zeroes the rest of RAM as for a cartridge and
jumps to the entry address. Any failed check is BOOT_NO_SECTOR, and the next device in the order is tried.
Partition type 1 would be a DFS volume; a pointer of 0 means the whole card is one legacy DFS volume, as today.

## Reserved: CMOS block

The last 64 words of the card (offsets 262080-262143) are reserved for the BIOS's settings: magic `V32C`,
version, the 16 setting values, a checksum. This would make SETUP persistent when a card is present.

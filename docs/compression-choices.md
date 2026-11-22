# SPACESAVE compression: the choices for a faster encoder (not implemented)

Status: a write-up for a decision. Nothing was changed. All figures are from `docs/PROPOSAL-STATUS.md` (seventh round) and `mod/ss_core.h`.

## Where the time goes now

Copying the 37 command files (310,000 words) of `C:\DOS` onto a `FORMAT MEM2: /S` volume takes 210 M instructions (a plain volume: 54 M); the
module files compress 2.46:1. After the write-back cache, the directory delta and the in-place hash, what is left is `ss_lz`: a plain LZSS
(flag byte + 8 items, a literal byte or a 2-byte match of length 3..66 at distance 1..1023) over a block of 256 words, coded as 1,024 bytes when the
words hold code (storage mode 2, "four bytes per word") or 256 bytes when they hold text (mode 1). The match finder hashes 3 bytes into 512 chains,
tries at most `SS_STEPS` = 16 links and costs about 100 instructions per byte position. On 32-bit code words that is four byte positions per word.

## The options

| | what it is | speed | ratio | format |
|---|---|---|---|---|
| **A. keep it** | the current encoder | 210 M for the C:\DOS copy | 2.46:1 on modules | n/a |
| **B. a word-aligned search for mode 2** | hash and compare whole 32-bit words; matches begin and end on word boundaries (distance and length in multiples of 4) | about 3x fewer positions, so the LZ part about 3x faster (measured estimate, not built) | lower: a match may not start inside a word, so byte-granular repeats (an immediate operand that shifts, packed strings) are lost. Expect a few percent to 15% worse on code; unknown, it must be measured on the 37 files | **the same format and decoder**: a match is still (length 3..66 bytes, distance 1..1023 bytes), the encoder just chooses multiples of 4. Volumes written either way read with either; the map word does not change; no layout version bump |
| **C. fewer steps** (`SS_STEPS` 16 to 8) | shorter hash chains | 2% less time | 2% worse (measured in round 7) | same |
| **D. a longer window or max length** | distance up to 4095, length up to 130 | slower | better, maybe 3-6% | **changes the token layout** (12-bit distance): a new storage mode or layout 2; old volumes must be read by both decoders |
| **E. a fast path for all-zero and repeated words** | skip the search where a word equals the previous one, or the block is mostly zero (BSS-like) | large for sparse blocks, nothing for dense code | same or better | same; the all-zero block already costs no clusters |
| **F. compress at close, not at eviction** (already done) | | | | |
| **G. a second pass only when the card is nearly full** | store LZ-fast at write time, recompress with the full search during idle (`poll`) | writes fast, space recovered later | final ratio as A | same, but needs a background step the driver does not have ("there is no background recompression") |

## Trade-offs

* **Compatibility is not the problem with B, C, E, G**: the decoder is untouched, so a volume made by the new encoder is readable by every older
  V32DOS, and the host tool `v32mem` (which has its own copy of the codec in `tools/`) needs no change to *read*. If `v32mem` is to *write* volumes it should
  use the same encoder, but it need not: any valid LZSS stream is accepted.
* **D is the only one that touches the format**, so it is the one to avoid unless the ratio matters more than the copy time.
* **The speed gain is bounded by what is left**: LZ is the dominant remaining cost, but a copy also decodes blocks, writes the card and the directory.
  If B really made the LZ part three times faster, the C:\DOS copy would go from about 210 M to roughly 130 M, not to 54 M.
* **The ratio cost of B decides it.** Spare space on a card is a user-visible figure (`FREE`, "N usable"); a slower copy is a one-time wait. For a card
  that is mostly written once (installs, Zork), A is fine. For a card that is rewritten often (a work volume), B or G pay off.

## Suggested path if it is done

1. Build B behind a compile-time switch (`SS_WORDALIGN`), keep the stream format, and measure on the 37 `C:\DOS` files and on CC.COM: instructions
   (v32sim `--profile-by`/`stats`) and the compressed size. Accept it if the ratio drops by less than about 5% and the time by about a third or more.
2. If it does not, do C (free, 2%) and E (sparse blocks) and stop.
3. G only if there is a use for idle time (`poll` already runs before each prompt).

No upstream (v32cc, v32as, v32sim, v32opt) change is involved in any of these.

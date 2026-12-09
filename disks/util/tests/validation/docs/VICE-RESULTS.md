# Observed VICE baseline

Run on Debian with a headless build of the
[Kawari VICE fork with the co-processor](https://github.com/omnicron-c64/vicii-kawari-vice)
(commit `f89e63e6540980057910ccf7a61007b1e98b527d`), which reports firmware 1.20
and capability bytes `$CB/$01`. The build has local screenshot/palette-capture
changes only. No emulator fixes were applied. Re-run 2026-12-08 with the
current bench: same 12 failures.

| Run | Completed | Passed | Failed | Skipped |
|---|---:|---:|---:|---:|
| vice-pal-prg | 116 | 104 | 12 | 0 |
| vice-ntsc-prg | 116 | 104 | 12 | 0 |
| vice-pal-d64 | 116 | 104 | 12 | 0 |

All runs reached the native completion breakpoint and produced valid result
records. The disk run uses normal VICE autostart of the D64 and its BASIC SYS
stub. The runner correctly returns failure for this baseline: completion does
not turn failing assertions into a pass. Hardware results remain NOT RUN.

## Failing cases

| ID (hex) | Case | First expected / actual | Location / index |
|---|---|---|---|
| 02 | Deactivate, ignore writes, and unlock VIC2 again (fails on 1.20 firmware) | `$5A` / `$A5` | `$D03B` / `$0000` |
| 06 | Port A decrement wrap | `$FF` / `$00` | `$D03A` / `$0000` |
| 07 | Port A decrement page wrap | `$11` / `$12` | `$D03A` / `$0000` |
| 0A | Port B decrement wrap | `$FF` / `$00` | `$D03D` / `$0000` |
| 0B | Port B decrement page wrap | `$11` / `$12` | `$D03D` / `$0000` |
| 40 | DRAM to VRAM: CIA bank 0, CPU address high bits ignored | `$A7` / `$3D` | `$5000` / `$0000` |
| 41 | DRAM to VRAM: CIA bank 1, CPU address high bits ignored | `$A7` / `$00` | `$5000` / `$0000` |
| 42 | DRAM to VRAM: CIA bank 2, CPU address high bits ignored | `$A7` / `$00` | `$5000` / `$0000` |
| 43 | DRAM to VRAM: CIA bank 3, CPU address high bits ignored | `$A7` / `$FE` | `$5000` / `$0000` |
| 45 | VRAM to DRAM with guard bytes in CIA bank 3 | `$6D` / `$FF` | `$E100` / `$0000` |
| 64 | 2bpp blit raster operation/transparency $08 | `$A5` / `$80` | `$5000` / `$0000` |
| 65 | 2bpp blit raster operation/transparency $18 | `$88` / `$08` | `$5000` / `$0001` |

DRAM failure actual bytes can change with program layout/boot state; the stable
evidence is the case, expected value, failing address/index and source-level
routing error. Do not use a particular random/ROM read value as a golden result.

## Interpretation from installed source

1. **Deactivation is deliberately different in VICE.** `vicii_store`, case
   `$3F`, invokes `vicii_custom` for mask `$80` instead of disabling extensions.
   The attempted disabled-port write therefore still changes VRAM. This is an
   emulator compatibility difference; the bench follows the hardware contract.
   (VICE's own unlock clears its counter correctly, so with deactivation made
   to work as on hardware, case 02 passes in VICE.)
2. **Auto-decrement borrows on the wrong transition.** `autoincdec` decrements
   the low byte and borrows when the new value is zero. Borrow belongs at the
   transition from old low byte zero to new `$FF`. Both ports fail the two
   wrap assertions; ordinary increments/full-memory transfers pass.
3. **DRAM DMA does not mask programmed high bits.** `do_dma_xfer` adds the CIA
   bank to the full source/destination value instead of masking with `$3FFF`.
   Its `mem_bank_read/write` first argument also incorrectly uses the VIC bank
   number as a VICE monitor memory-space selector (current/RAM/ROM/I/O). Bank
   3 writes into RAM under KERNAL are therefore rejected. The 14-bit DRAM-to-
   VRAM control passes; the high-bit masking cases and bank-3 write test fail.
4. **2bpp transparency loses the destination pixel.** The transparent branch
   in `do_blit` preserves `((blit_d & 0b11) >> 6)`, which is always zero.
   The current destination pixel is in the top two bits. Tests for transparent
   source colors 0 and 1 expose this; 4bpp transparency and copy/OR/AND/XOR pass.

These findings are based on native execution plus inspection of the fork's
`src/viciisc/vicii-mem.c`, with monitor bank semantics confirmed in
`src/c64/c64mem.c`. They are not claims that physical hardware has
the same faults. Keep the tests unchanged when comparing hardware.

## Graphics evidence

Automated PAL image checks: **PASS**. Five captures each compare 128,000
active output samples (640,000 total): packed 320/640/160 modes, sprite
placement, and a single-entry RGB change. All expected pixels are calculated
from the programmed pattern. Palette centers are independently checked against
the requested 6-bit RGB targets with renderer rounding tolerance.

The oracle models the documented 320-mode half-pixel phase and border clipping;
other modes begin at the display-window origin. It does not silently crop off
the pixel ruler or ignore mismatches. See `build/vice-pal-prg/visual-results.json`.

All eight visual screens were captured. 80-column attribute timing, the cell
bitmap and enhanced multicolor are provided for interactive review; they are
not counted as pixel-oracle passes. Static captures cannot prove blink timing
or electrical output quality. View the PNGs and perform the hardware
checklist.

## Reproduction

Commands are in README.md. Every run directory contains `run.mon`, `vice.log`,
`results.bin`, `results.json` and `summary.png`; PAL PRG also contains the eight
visual captures. A future emulator change should keep passing cases passing
and reduce the failures against the same hardware expectations.

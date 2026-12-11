# Observed VICE results

Bench version 2026-12-10, 117 cases. VICE is a headless `x64sc` built from
randyrossi/vicii-kawari-vice `main` (`98491f1`, which has the
`-VICIIkawaricolor <rgb|yuv>` option) plus the headless screenshot palette
refresh from vicii-kawari-vice PR #8. Run on Debian with
`tools/run_vice.py --color rgb|yuv`.

`rgb` displays the RGB registers `$40-$7F` and reports CAP LO/HI `$CB/$03`;
`yuv` displays luma/phase/amplitude `$A0-$CF` and reports `$D4/$03`.

| Run | CAP LO/HI | Completed | Passed | Failed | Skipped |
|---|---|---:|---:|---:|---:|
| PAL PRG, rgb | `$CB/$03` | 117 | 109 | 7 | 1 (`75`) |
| NTSC PRG, rgb | `$CB/$03` | 117 | 109 | 7 | 1 (`75`) |
| PAL D64, rgb | `$CB/$03` | 117 | 109 | 7 | 1 (`75`) |
| PAL PRG, yuv | `$D4/$03` | 117 | 109 | 7 | 1 (`6C`) |
| NTSC PRG, yuv | `$D4/$03` | 117 | 109 | 7 | 1 (`6C`) |
| PAL D64, yuv | `$D4/$03` | 117 | 109 | 7 | 1 (`6C`) |
| PAL PRG, raw CAP_LO forced to `$33` (early 1.20 order) | `$DC/$03`, shown `OLD 33` | 117 | 110 | 7 | 0 |

- **rgb:** `6C` (RGB palette readback) passes; `75` (composite readback) skips
  because CAP_LO bit 4 is clear. **yuv:** the reverse. `run_vice.py --color`
  accepts only the other scheme's palette case as an expected skip.
- **Forced `$33`:** a test build that replaces the CAP_LO read with `$33`, the
  value an early 1.20 Mini (MAINLH) returns. The bench recognises the reversed
  order, uses `$DC` and runs every case.
- **Older VICE** (before `5894edc` "Make sure autoinc behavior matches HDL" and
  `98491f1` "Make simulator unlock/lock behavior match HDL") also fails `02`
  (`$80` did not deactivate), `06`, `07`, `0A` and `0B` (auto-decrement borrow).

## The 7 failures

| ID (hex) | Case | First expected / actual | Location / index |
|---|---|---|---|
| 40 | DRAM to VRAM: CIA bank 0, CPU address high bits ignored | `$A7` / `$3D` | `$5000` / `$0000` |
| 41 | DRAM to VRAM: CIA bank 1, CPU address high bits ignored | `$A7` / `$00` | `$5000` / `$0000` |
| 42 | DRAM to VRAM: CIA bank 2, CPU address high bits ignored | `$A7` / `$D0` | `$5000` / `$0000` |
| 43 | DRAM to VRAM: CIA bank 3, CPU address high bits ignored | `$A7` / `$39` | `$5000` / `$0000` |
| 45 | VRAM to DRAM with guard bytes in CIA bank 3 | `$6D` / `$FF` | `$E100` / `$0000` |
| 64 | 2bpp blit raster operation/transparency $08 | `$A5` / `$80` | `$5000` / `$0000` |
| 65 | 2bpp blit raster operation/transparency $18 | `$88` / `$08` | `$5000` / `$0001` |

The DRAM "actual" bytes depend on what happens to be in memory; the stable
evidence is the case, expected value and address.

1. **DRAM DMA does not mask the programmed high bits.** `do_dma_xfer` adds the
   CIA bank to the full source/destination value instead of masking with
   `$3FFF`. Its `mem_bank_read/write` first argument also uses the VIC bank
   number as a monitor memory-space selector (current/RAM/ROM/I/O), so bank 3
   writes into RAM under the KERNAL are rejected. The 14-bit DRAM-to-VRAM
   control case passes.
2. **2bpp transparency loses the destination pixel.** The transparent branch
   in `do_blit` keeps `((blit_d & 0b11) >> 6)`, which is always zero; the
   destination pixel is in the top two bits. 4bpp transparency and
   copy/OR/AND/XOR pass.

These come from native execution plus reading `src/viciisc/vicii-mem.c`
(monitor bank semantics in `src/c64/c64mem.c`). They are emulator
differences, not claims about the RTL.

## Graphics

`check_visuals.py --color rgb` passes screens 3, 4, 5, 7 and 8 with 0
mismatches (packed 320/640/160 modes, sprite placement, single RGB entry
change), and screen 9 shows colour 1 unchanged in rgb mode. `--color yuv`
checks screen 9: every cell matches its bar, the 16 bars are distinct, and
colour 1 changes from start-up `(201,201,201)` to `(159,91,59)`. Screens 1, 2
and 6 (80 columns, cell bitmap, enhanced multicolor) are for review by eye;
static captures cannot prove blink timing or electrical output.

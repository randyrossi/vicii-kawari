# Observed VICE results

Bench version 2026-12-11B, 124 cases. VICE is a headless `x64sc` built from
randyrossi/vicii-kawari-vice `main` at `2c4169e` ("Fix discrepency between HDL
and simulator behavior"), plus the headless screenshot palette refresh from
vicii-kawari-vice PR #8. Run on Debian with `tools/run_vice.py --color rgb|yuv`.

`rgb` displays the RGB registers `$40-$7F` and reports CAP LO/HI `$CB/$03`;
`yuv` displays luma/phase/amplitude `$A0-$CF` and reports `$D4/$03`.

| Run | CAP LO/HI | Completed | Passed | Failed | Skipped |
|---|---|---:|---:|---:|---:|
| PAL PRG, rgb | `$CB/$03` | 124 | 122 | 1 (`7A`) | 1 (`75`) |
| NTSC PRG, rgb | `$CB/$03` | 124 | 122 | 1 (`7A`) | 1 (`75`) |
| PAL D64, rgb | `$CB/$03` | 124 | 122 | 1 (`7A`) | 1 (`75`) |
| PAL PRG, yuv | `$D4/$03` | 124 | 122 | 1 (`7A`) | 1 (`6C`) |
| NTSC PRG, yuv | `$D4/$03` | 124 | 122 | 1 (`7A`) | 1 (`6C`) |
| PAL D64, yuv | `$D4/$03` | 124 | 122 | 1 (`7A`) | 1 (`6C`) |

- **`7A`, enhanced sprites after a deactivate:** in `vicii.v`, `sprite_enh_en`
  is held at 0 while `extra_regs_activated` is 0, so after `$80` to `$D03F`
  and a new `VIC2`, `$E0` reads 0 and the sprites are legacy until it is
  written again (the bases are kept). VICE keeps `sprite_enh_en` and only
  masks it while deactivated (`vicii_sprite_enh()`), so `$E0` reads back the
  old value (`$81`) and the sprites come back enhanced.
- **Enhanced sprites otherwise match:** `76`-`79`, `7B` and `7C` pass, and
  screens 10 and 11 match the expected colours with 0 mismatches.
- **Early 1.20 capability order (bench 2026-12-10):** a build that forced the
  raw CAP_LO to `$33` gave 117 pass, 0 fail, 0 skip, shown as
  `DC 03 OLD 33`.
- **rgb:** `6C` (RGB palette readback) passes; `75` (composite readback) skips
  because CAP_LO bit 4 is clear. **yuv:** the reverse. `run_vice.py --color`
  accepts only the other scheme's palette case as an expected skip; every run
  above exits 1 only because of `7A`.
- **Graphics:** `check_visuals.py --color rgb` passes screens 3, 4, 5, 7, 8, 10
  and 11 with 0 mismatches (packed 320/640/160 modes, sprite placement, single RGB
  entry change, enhanced sprite colours) and screen 9 with colour 1 unchanged; `--color yuv` passes
  screen 9 (every cell matches its bar, the 16 bars are distinct, colour 1
  changes). Screens 1, 2 and 6 (80 columns, cell bitmap, enhanced multicolor)
  are for review by eye; static captures cannot prove blink timing or
  electrical output.

## Earlier VICE builds

Before enhanced sprites were added, the bench found five differences from the
RTL; all are fixed in `main`:

| Cases | Difference | Fixed by |
|---|---|---|
| `02` | `$80` to `$D03F` was a development hook instead of deactivating | `98491f1` |
| `06`, `07`, `0A`, `0B` | Port auto-decrement borrowed one step early | `5894edc` |
| `40-43` | DRAM DMA added the CIA bank to the full address instead of using `addr[13:0]` | `2c4169e` |
| `45` | DMA to DRAM in CIA bank 3 went through the monitor bank selector and was rejected under the KERNAL | `2c4169e` |
| `64`, `65` | 2bpp transparency dropped the destination pixel (`(blit_d & 0b11) >> 6`) | `2c4169e` |

With `f89e63e` (before all of these) the bench gives 104 pass, 12 fail, 1 skip.

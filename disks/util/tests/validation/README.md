# Kawari 1.20 validation bench

One native C64 program that checks the Kawari 1.20 extended features: 116
automated cases with exact expected values, plus eight graphics screens to
check by eye. It is meant as a regression suite: run it on a board (or in the
Kawari VICE fork) before and after a firmware change and compare the results.

The automated cases cover: identity and capability bytes, extension
activation, the VRAM ports (increment, decrement, wrap, index addition), the
overlay registers, all 64 KB of VRAM, the UMUL/UDIV/SMUL/SDIV maths unit, VRAM
fill and copy, DRAM/VRAM DMA in all four CIA banks, the 2bpp and 4bpp blitter
(every raster operation, transparency and sub-byte alignment), RGB and
extended palettes, hires sprite collisions and the optional 6502
co-processor. Every case and its ID is in [docs/CASES.md](docs/CASES.md);
[docs/FEATURES.md](docs/FEATURES.md) lists every 1.20 feature and how it is
(or should be) verified.

Cases that need a feature the board doesn't report in its capability bytes
(hires modes, RGB palette, co-processor) are skipped, not failed.

## Running it

Build it (below), or use a prebuilt copy, then:

```basic
LOAD"KAWARI-TEST",8,1
RUN
```

or load `build/kawari-test.prg` with any PRG loader and `RUN` (it starts at
SYS 2064). Use a fresh boot at normal CPU speed. The bench is a diagnostic: it
overwrites all of VRAM, main RAM, the CIAs and the interrupt vectors, so reset
before loading other software.

The result screen appears after the automated cases. **Counts and IDs are
hex.** Green border: every case that ran passed. Red: at least one failed.
Yellow: unsupported or stopped. STATE `01` means the run completed, `02` means
no Kawari 1.20 was found, `03` means an operation timed out (the bench stops
rather than issue more commands to a stuck engine). FIRST FAIL gives the ID of
the first failed case.

Press SPACE to step through the graphics screens:

1. 80-column text: generated font, blink, underline, reverse and alternate font.
2. 640x200 cell-colour bitmap: eight repeating bit patterns and 16 cell colours.
3. 320x200x16: 16 bars and a single-pixel ruler in the bottom 16 lines.
4. 640x200x4: four repeating colours and a single-pixel ruler.
5. 160x200x16: 16 bars and a single-pixel ruler.
6. Enhanced multicolor: eight palettes, interleaved narrow and wide cells.
7. A solid 24x21 sprite over the packed 320-mode pattern.
8. RGB palette change: colour 1 changes from violet to white everywhere.

The next SPACE restores the summary and the starting palettes. The bench never
unlocks SPI, writes flash, saves to EEPROM, or changes the video standard or
output sync. [docs/HARDWARE.md](docs/HARDWARE.md) is a run sheet for hardware
testing, including how to read back every failure record.

## Known result on 1.20 firmware: case 02

Case 02 switches the extensions off (`$80` to `$D03F`), checks that a port
write is ignored, then unlocks again with a plain `VIC2`. On 1.20 hardware that
second unlock fails, so case 02 fails. In `hdl/registers_common.vi` the "2"
branch sets `extra_regs_activated` but leaves `extra_regs_activation_ctr` at 3,
and "V" only advances the counter from 0. After a deactivate, "V" does nothing
and "I" then resets the counter, so the sequence never completes. The fix is
to clear the counter on "2" (and let "V" set it to 1 from any state).

After case 02 the bench unlocks the robust way (any other byte to `$D03F`
first, which clears the counter, then `VIC2`) and runs every other case, so a
board with this bug otherwise gets a full result. The bench also unlocks that
way at start-up, so it works after another program has switched the
extensions off.

## Building

Python 3.10 or newer:

```sh
python3 -m pip install -r requirements.txt
make            # or: python3 tools/build.py
```

`py65` assembles the generated 6502 source; the PRG itself has no
dependencies. The build writes `build/kawari-test.prg`, a 35-track
`build/kawari-test.d64`, monitor symbols (`build/symbols.vs`), a manifest with
the PRG's SHA-256, the complete generated assembly, and `docs/CASES.md`.
Expected values are computed in Python independently of any emulator (for
example the blitter cases use a pixel-array model). Program and data must stay
below `$C000`; the builder checks this, and checks that the DRAM DMA test
pages can't overwrite the case that is running.

## Running it in VICE

`tools/run_vice.py` runs the PRG in a Kawari `x64sc` (headless build) with
monitor breakpoints, saves the result buffer and screenshots, and decodes it:

```sh
python3 tools/run_vice.py --vice <vice>/src/x64sc --data <vice>/data --visuals
python3 tools/run_vice.py --vice <vice>/src/x64sc --data <vice>/data --standard ntsc
python3 tools/run_vice.py --vice <vice>/src/x64sc --data <vice>/data --media d64
python3 tools/check_visuals.py build/vice-pal-prg
```

It exits 1 unless every case passed. VICE currently fails 12 cases; they are
emulator differences, explained in [docs/VICE-RESULTS.md](docs/VICE-RESULTS.md).
`check_visuals.py` compares the 320/640/160 packed modes, the sprite and the
palette change pixel by pixel against the programmed pattern.

## Result buffer

`$C000-$C7FF` in main RAM holds the raw results. Header:

| Offset | Meaning |
|---|---|
| 0..3 | `4B 57 54 01` (`KWT`, format 1) |
| 4 | State: 0 running, 1 complete, 2 unsupported, 3 timeout |
| 5 / 6 / 7 | Pass / fail / skip counts |
| 8 / 9 | Firmware major / minor |
| 10 / 11 | Capabilities low / high |
| 12 / 13 | Overlay chip model / initial `$D034` read |
| 14 / 15 | Current case ID / completed record count |
| 32 onward | Eight bytes per case, in manifest order |

Each record is: ID, status, expected byte, actual byte, address (LE), sub-index
(LE). Status: 1 pass, 2 fail, 3 skip, 4 timeout, 0 not run. Only the first
mismatch in a case is kept. For array checks the address is the base and the
sub-index is the offset; full-VRAM checks give the VRAM address as the
sub-index; register checks give the register; overlay checks give the overlay
index.

## Results so far

| Target | Result |
|---|---|
| Kawari VICE fork (PAL, NTSC, D64) | 104 pass, 12 fail (emulator differences, see VICE-RESULTS) |
| Kawari 1.20 core on a Turbo Chameleon 64 | 116/116 (its activation counter is fixed) |
| Real Kawari boards, 1.20 | case 02 fails as above; full runs with this version pending |

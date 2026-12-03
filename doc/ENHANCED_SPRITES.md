# Enhanced Sprites

Enhanced sprites add two extra bitplanes to the legacy hires (single color) sprite. An enhanced sprite is still 24x21 pixels and is positioned, expanded, prioritized and collided exactly like a legacy sprite, but each pixel is 3 bits instead of 1, giving 7 colors plus transparent. The colors come from the [Extended Palette Indices](REGISTERS.md#extended-palette-indices) so each sprite can show 7 of any of the 16 colors.

Enhanced sprites are available on builds with hires modes and 64k of video memory (all current rev 4G and 4H variants except the 15khz one, which has no hires modes). Check bit 2 of CAP_HI (extra register 0x88) to detect the feature.

They work in every video mode, legacy or hires.

## Enabling

Enhanced sprites can only be enabled after the Kawari extensions have been activated (by writing "VIC2" to 0xd03f, see [REGISTERS.md](REGISTERS.md)). The enable register is only reachable through the extra register overlay, writes to it are ignored unless the extensions are active, and the enable bits have no effect while the extensions are not active.

Extra Register | Name | Description
---------------|------|------------
0xe0 | SPRITE_ENH | Enhanced sprite enable. One bit per sprite (bit 1 = sprite 0 ... bit 8 = sprite 7). Read/Write.
0xe1 | SPRITE_ENH_BASE_MSB | Bit 8 of the plane base of each sprite. One bit per sprite (bit 1 = sprite 0 ... bit 8 = sprite 7), like the sprite X MSB register 0xd010. Read/Write.
0xe8 - 0xef | SPRITE_ENH_BASE0 - SPRITE_ENH_BASE7 | Low 8 bits of the plane base of sprites 0 - 7. Read/Write. See [Sprite Data](#sprite-data).

SPRITE_ENH is 0 after a cold boot, after a CPU reset and whenever the extensions are deactivated (BIT 8 of VIDEO_MEM_FLAGS), so a program must set it every time it starts. The plane base registers are 0 after a cold boot and after a CPU reset and keep their value when the extensions are deactivated. None of these registers is ever saved to the EEPROM, and writes to them are ignored unless the extensions are active.

    LDA #32          ; extra register overlay on
    STA $d03f
    LDA #0
    STA $d03a
    LDA #$e0         ; SPRITE_ENH
    STA $d039
    LDA #%00000001   ; sprite 0 is enhanced
    STA $d03b

A sprite is drawn as an enhanced sprite when its SPRITE_ENH bit is 1 and its multicolor bit in 0xd01c is 0. A sprite with its multicolor bit set is always a legacy multicolor sprite, whatever SPRITE_ENH says. Sprites with their SPRITE_ENH bit clear behave exactly as they do on a stock VIC-II.

## Sprite Data

Plane 0 is the legacy sprite data. Nothing changes: the sprite pointer is read from the end of the video matrix and the 63 data bytes are read from DRAM at pointer * 64.

Planes 1 and 2 are read from Kawari video memory and can be anywhere in its 64k. Video memory is treated as 512 blocks of 128 bytes. One block holds both extra planes of one sprite image, each in the same 63 byte layout as the legacy data (3 bytes per row, 21 rows):

Offset in block | Contents
----------------|---------
0 - 62 | Plane 1, 63 bytes
63 | unused
64 - 126 | Plane 2, 63 bytes
127 | unused

Every sprite has a 9 bit plane base register. The block a sprite reads its planes from is its plane base plus its legacy sprite pointer:

    block           = (base[sprite] + sprite_pointer) & 511
    plane 1 address = block * 128           (63 bytes)
    plane 2 address = block * 128 + 64      (63 bytes)

where

    base[n]        = SPRITE_ENH_BASE_MSB bit n * 256 + SPRITE_ENH_BASEn
    sprite_pointer = the byte the VIC reads from the end of the video matrix for that sprite (0-255)

The sum is 9 bits and the carry is dropped, so the blocks wrap around from the end of video memory to the start.

Plane | Pixel bit | Location
------|-----------|---------
0 | bit 0 | DRAM, pointer * 64 (legacy)
1 | bit 1 | Video memory, ((base + pointer) & 511) * 128
2 | bit 2 | Video memory, ((base + pointer) & 511) * 128 + 64

Some examples:

Base | Sprite pointer | Block | Plane 1 | Plane 2
-----|----------------|-------|---------|--------
0x000 | 0x00 | 0x000 | 0x0000 | 0x0040
0x000 | 0x80 | 0x080 | 0x4000 | 0x4040
0x000 | 0xff | 0x0ff | 0x7f80 | 0x7fc0
0x040 | 0x80 | 0x0c0 | 0x6000 | 0x6040
0x100 | 0x0d | 0x10d | 0x8680 | 0x86c0
0x1ff | 0x01 | 0x000 | 0x0000 | 0x0040

### Why the sprite pointer is part of the address

Most programs animate a sprite by changing its sprite pointer. Because the pointer is added to the base, the extra planes follow the animation with no other register write: lay the extra planes out in video memory in the same order as the legacy sprite images are laid out in DRAM and set the base once.

* With all bases left at 0, sprite pointer p uses block p, so the planes for every possible sprite image fit in the first 32k of video memory (0x0000-0x7fff) in sprite pointer order.
* Sprites that use the same sprite pointer share plane 0. Give them different bases and they can still have different extra planes, for example the same shape in different colors.
* A second copy of the planes at a different base is a cheap way to switch a whole set of images at once. For example, a program that mirrors its sprite data in DRAM when a character turns around can keep the left facing planes at one base and the right facing planes at another, and only has to write the base register when the character turns.
* To read a sprite's planes from a fixed block regardless of the pointer, set base = (block - pointer) & 511 whenever the pointer is changed.

The planes are fetched on every raster line the sprite is displayed, at the time the legacy data is fetched, so a change to a base register or to the planes themselves takes effect from the next sprite data fetch. Change them outside the sprite's lines, as you would the sprite pointer, to avoid a torn sprite.

### Keeping clear of other video memory uses

Nothing reserves video memory for sprite planes. Place them where the program has nothing else:

* A 32k bitmap (hires modes 010 and 011) uses 32000 bytes of its 32k page. The 768 bytes after it (0x7d00-0x7fff in the first page, 0xfd00-0xffff in the second) are free, which is 6 blocks per page: blocks 0x0fa-0x0ff and 0x1fa-0x1ff.
* In text and 16k bitmap modes the planes can go anywhere the character set, matrix, color and bitmap bases are not pointed at.
* The co-processor, DMA and blitter share the same video memory.

### Writing the registers and the planes

    LDA #32          ; extra register overlay on
    STA $d03f
    LDA #0
    STA $d03a
    LDA #$e8         ; SPRITE_ENH_BASE0
    STA $d039
    LDA #$40         ; sprite 0 base = 0x040
    STA $d03b
    LDA #$e1         ; SPRITE_ENH_BASE_MSB
    STA $d039
    LDA #0           ; bit 8 of every base is 0
    STA $d03b

The planes are written like any other video memory. With sprite 0's base at 0x040 and its sprite pointer at 0x80 the block is 0x0c0, which is address 0x6000:

    LDA #1           ; overlay off, port 1 auto increment
    STA $d03f
    LDA #$00         ; block 0x0c0 * 128 = 0x6000
    STA $d039
    LDA #$60
    STA $d03a
    LDA #$ff
    STA $d03b        ; plane 1, 1st byte of 1st row, and so on for 63 bytes
                     ; then one unused byte, then the 63 bytes of plane 2

A sprite that is not enhanced never reads from video memory.

## Colors

Pixel value 0 is transparent. Values 1-7 are looked up in the extended palettes (extra registers 0xd0-0xdf), which are 8 palettes of 4 color indices:

    int4_t extended_palette[8][4]

The low 3 bits of the sprite's own color register (0xd027 + sprite number) select the starting palette p. The sprite uses the 8 entries starting there, that is palette p followed by palette (p + 1) & 7:

Pixel value | Color
------------|------
0 | transparent
1 | extended_palette[p][1]
2 | extended_palette[p][2]
3 | extended_palette[p][3]
4 | extended_palette[(p + 1) & 7][0]
5 | extended_palette[(p + 1) & 7][1]
6 | extended_palette[(p + 1) & 7][2]
7 | extended_palette[(p + 1) & 7][3]

Notes:

* extended_palette[p][0] is never shown by a sprite using starting palette p.
* Sprites using adjacent starting palettes share four entries. Use only even values of p for four completely independent sets of 7 colors.
* Bit 4 (value 8) of the sprite color register is ignored for an enhanced sprite and should be written as 0.
* The extended palettes are 0 after reset and are not saved, so an enhanced sprite is all black until the program sets them.
* The same 32 entries are used by the enhanced multicolor character mode (LEGACY ENHANCED MODE 111). If both are in use they share the table. Entry 0 of each palette is the 'background' entry in that mode and is the one a sprite starting at that palette never uses.
* A sprite with only plane 0 data shows extended_palette[p][1], not the color index in its color register.
* 0xd025 and 0xd026 (sprite multicolor 0 and 1) are not used by enhanced sprites.
* Changes to the sprite color register take effect on the same pixel they would for a legacy sprite, so the starting palette can be changed part way down or across a sprite with a raster split.

## Unchanged Behavior

Everything other than where the extra data comes from and how the color is chosen is the same as a legacy hires sprite:

* Position, X and Y expansion, enable, DMA timing and CPU cycle stealing. The extra planes are fetched from Kawari's own video memory during the same cycles as the legacy fetches and cost no extra CPU time.
* Sprite to sprite priority (lower sprite number in front) and sprite to background priority (0xd01b).
* Collisions. Any non zero pixel value is a solid pixel for both sprite to sprite (0xd01e) and sprite to background (0xd01f) collisions. A pixel with value 0 never collides.
* Sprites in hires modes. See [Sprite Collisions in Hires Modes](REGISTERS.md#sprite-collisions-in-hires-modes).

## Implementation Notes

* hdl/hires_addressgen.v fetches plane 1 and plane 2 from video memory port B on the legacy s-access half cycles of an enhanced sprite (cycle types VIC_HS1, VIC_LS2, VIC_HS3). The address is set on phi_phase_start[2] and [6] and the data latched on [4] and [8].
* The address is {block[8:0], plane, mc[5:0]} where block is the 9 bit sum of the sprite's plane base and its sprite pointer, plane is 0 for plane 1 and 1 for plane 2 and mc is the sprite's legacy 6 bit data counter. One 9 bit adder is shared by all sprites.
* The plane base registers are sprite_enh_base_lo (8 x 8 bits) and sprite_enh_base_hi (8 bits) in hdl/registers_common.vi, written and read in hdl/registers_ram.vi.
* hires_color_data and hires_pixel_data are re-used to carry the plane 1 and plane 2 bytes to hdl/sprites.v. Outside of the display fetch window (cycle 14 high to cycle 54 low) those registers hold sprite plane data, not screen data. The hires pixel sequencer only loads its shifters from data fetched inside the window.
* hdl/sprites.v shifts the two bytes into a 24 bit shift register per plane on the same tick the legacy byte is shifted in. The plane registers shift along with the legacy register so expansion and the sprite DMA halt logic apply to all three planes.
* The 2 bit pixel value each sprite hands to the pixel sequencer has bit 1 set for any non zero enhanced pixel, as for a solid legacy hires pixel. The 3 bit value of the front most sprite is carried separately through the same 6 pixel delay as the active sprite number and looked up in hdl/pixel_sequencer.v.
* Everything is under the ENHANCED_SPRITES define, set in hdl/common.vh when both HIRES_MODES and WITH_64K are defined.
* The vicii-kawari-vice emulator simulates enhanced sprites (src/viciisc: the registers and the plane address are in vicii-mem.c, the planes are fetched in vicii-fetch.c and drawn in vicii-draw-cycle.c).
* disks/util/tests/enhspr is a visual test that uses two different bases, one with bit 8 set.

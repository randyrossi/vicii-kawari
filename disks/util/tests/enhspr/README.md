# enhspr

Visual test for enhanced (3 bitplane) sprites. See
[doc/ENHANCED_SPRITES.md](../../../../doc/ENHANCED_SPRITES.md). Nothing is
checked automatically other than the read back of the enable and plane
base registers.

    make
    LOAD"ENHSPR.PRG",8
    RUN

The program exits with a message if Kawari is not detected or the enhanced
sprites capability bit (CAP_HI bit 2) is not set.

## What it does

1. Builds three planes of data for each of the 8 sprites.
2. Sets the extended palettes (extra registers 0xd0-0xdf).
3. Sets the plane base of every sprite (extra registers 0xe8-0xef and
   0xe1) and SPRITE_ENH (extra register 0xe0) to 0xff, reads them back and
   prints the values.
4. Shows all 8 sprites as hires (not multicolor) sprites over the 40 column
   screen. Sprites 0-3 are on the top row at normal size. Sprites 4-7 are on
   the bottom row expanded in X and Y.
5. On a key press, shows the same sprites over a 320x200x16 hires bitmap in
   the first 32k page of video memory (blue and light blue stripes).
6. On a key press, switches the bitmap to the second 32k page (dark grey and
   brown stripes).
7. On a key press, restores everything and exits.

## Where the sprite data is held

Sprite n uses sprite pointer 0xe4 + n. Plane 0 is ordinary sprite data in
C64 memory. Planes 1 and 2 are in Kawari video memory in the 128 byte block
selected by the sprite's plane base plus its sprite pointer:

    block   = (base + pointer) & 511
    plane 1 = block * 128
    plane 2 = block * 128 + 64

Sprites 0-3 use base 0x016 and sprites 4-7 use base 0x112 (bit 8 set through
SPRITE_ENH_BASE_MSB), which puts the planes of the first four in the tail of
the first 32k page of video memory and those of the last four in the tail of
the second.

Sprite | Pointer | Base | Block | Plane 0 (C64 DRAM) | Plane 1 (video mem) | Plane 2 (video mem)
-------|---------|------|-------|--------------------|---------------------|--------------------
0 | 0xe4 | 0x016 | 0x0fa | 0x3900 | 0x7d00 | 0x7d40
1 | 0xe5 | 0x016 | 0x0fb | 0x3940 | 0x7d80 | 0x7dc0
2 | 0xe6 | 0x016 | 0x0fc | 0x3980 | 0x7e00 | 0x7e40
3 | 0xe7 | 0x016 | 0x0fd | 0x39c0 | 0x7e80 | 0x7ec0
4 | 0xe8 | 0x112 | 0x1fa | 0x3a00 | 0xfd00 | 0xfd40
5 | 0xe9 | 0x112 | 0x1fb | 0x3a40 | 0xfd80 | 0xfdc0
6 | 0xea | 0x112 | 0x1fc | 0x3a80 | 0xfe00 | 0xfe40
7 | 0xeb | 0x112 | 0x1fd | 0x3ac0 | 0xfe80 | 0xfec0

Each plane is 63 bytes (3 bytes per row, 21 rows, most significant bit is
the left most pixel) followed by one unused byte.

The bitmaps in steps 5 and 6 fill bytes 0-31999 of each 32k page. The
sprite planes start at byte 32000 (0x7d00 / 0xfd00) of each page, so the
sprites must look identical in steps 4, 5 and 6.

## What you should see

Every sprite has the same layout apart from the bar in the middle:

Rows | Contents
-----|---------
0 | solid line, pixel value 7
1-8 | 8 vertical stripes 3 pixels wide, pixel values 0-7 from left to right. The first stripe is value 0 and is transparent.
9 | transparent
10 | a bar of pixel value 7 that is 3 * (sprite number + 1) pixels long
11 | transparent
12-19 | the stripes again in the opposite order, values 7-0 from left to right. The last stripe is transparent.
20 | solid line, pixel value 7

The bar gets one stripe width longer with each sprite, from 3 pixels for
sprite 0 to the full 24 pixels for sprite 7. This shows each sprite is
reading its own block for both extra planes.

Background and bitmap pixels must show through the transparent stripe and
through rows 9 and 11.

### Colors

The sprite color register of sprite n is set to n, so sprite n uses the 8
extended palette entries starting at palette n. The palettes are set so
that extended_palette[p][e] = ((p * 4 + e) % 15) + 1. The colors for pixel
values 1 to 7 are:

Sprite | 1 | 2 | 3 | 4 | 5 | 6 | 7
-------|---|---|---|---|---|---|---
0 | 2 red | 3 cyan | 4 purple | 5 green | 6 blue | 7 yellow | 8 orange
1 | 6 blue | 7 yellow | 8 orange | 9 brown | 10 lt red | 11 dk grey | 12 grey
2 | 10 lt red | 11 dk grey | 12 grey | 13 lt green | 14 lt blue | 15 lt grey | 1 white
3 | 14 lt blue | 15 lt grey | 1 white | 2 red | 3 cyan | 4 purple | 5 green
4 | 3 cyan | 4 purple | 5 green | 6 blue | 7 yellow | 8 orange | 9 brown
5 | 7 yellow | 8 orange | 9 brown | 10 lt red | 11 dk grey | 12 grey | 13 lt green
6 | 11 dk grey | 12 grey | 13 lt green | 14 lt blue | 15 lt grey | 1 white | 2 red
7 | 15 lt grey | 1 white | 2 red | 1 white | 2 red | 3 cyan | 4 purple

Sprite 7 starts at the last palette and wraps around to the first for pixel
values 4-7.

The top and bottom lines and the bar are the color in the 7 column.

A sprite that shows as a single color (the color in the 1 column, with the
stripes for values 2, 4 and 6 missing) is only seeing plane 0, which means
the extra planes are not being fetched.

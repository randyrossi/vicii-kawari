#include <stdio.h>
#include <string.h>
#include <cbm.h>
#include <6502.h>
#include <peekpoke.h>

#include "util.h"
#include "kawari.h"
#include "data.h"
#include "menu.h"

// Color Creator
//
// Edits the RGB palette and the composite luma/phase/amplitude, black
// level and color burst values in real time (RGBED and COMPED in one)
// and saves a small program to disk that sets the same values again.
// Nothing is ever persisted to the EEPROM/flash.

#define SL 3            // start line
#define NUM_PRESETS 3

#define NUM_COLS 7      // R G B Lu Ph Am + black level/burst column
#define COL_OTHER 6

// Registers the saved program sets: 16*3 RGB, 16*3 composite,
// black level and burst amplitude
#define NUM_VALUES 98

#define MAX_NAME 16

// From stub.s
extern const unsigned char stub[];
extern const unsigned int stub_size;

static struct regs r;

static char* color_name[16] = {
    "black  ", "white  ", "red    ", "cyan   ",
    "purple ", "green  ", "blue   ", "yellow ",
    "orange ", "brown  ", "pink   ", "d. gray",
    "gray   ", "l.green", "l.blue ", "l.gray ",
};

static unsigned char preset_num = 0;

static const unsigned char preset[NUM_PRESETS][48] = {
{
  0x00,0x00,0x00, 0xff,0xff,0xff, 0xaf,0x2a,0x29, 0x62,0xd8,0xcc,
  0xb0,0x3f,0xb6, 0x4a,0xc6,0x4a, 0x37,0x39,0xc4, 0xe4,0xed,0x4e,
  0xb6,0x59,0x1c, 0x68,0x38,0x08, 0xea,0x74,0x6c, 0x4d,0x4d,0x4d,
  0x84,0x84,0x84, 0xa6,0xfa,0x9e, 0x70,0x7c,0xe6, 0xb6,0xb6,0xb5,
},
{
  0x00,0x00,0x00, 0xFF,0xFF,0xFF, 0x67,0x37,0x2B, 0x70,0xA3,0xB1,
  0x6F,0x3D,0x86, 0x58,0x8C,0x42, 0x34,0x28,0x79, 0xB7,0xC6,0x6E,
  0x6F,0x4E,0x25, 0x42,0x38,0x00, 0x99,0x66,0x59, 0x43,0x43,0x43,
  0x6B,0x6B,0x6B, 0x9A,0xD1,0x83, 0x6B,0x5E,0xB5, 0x95,0x95,0x95,
},
{
  0x00,0x00,0x00, 0xFF,0xFF,0xFF, 0x68,0x37,0x2b, 0x70,0xa4,0xb2,
  0x6f,0x3d,0x86, 0x58,0x8d,0x43, 0x35,0x28,0x79, 0xb8,0xc7,0x6f,
  0x6f,0x4f,0x25, 0x43,0x39,0x00, 0x9a,0x67,0x59, 0x44,0x44,0x44,
  0x6c,0x6c,0x6c, 0x9a,0xd2,0x84, 0x6c,0x5e,0xb5, 0x95,0x95,0x95,
}
};

// Values when the program started, for revert
static unsigned char original[NUM_VALUES];

// The program being saved: stub + (reg,val) pairs + terminator
static unsigned char prg[512];

static unsigned char rd(unsigned char reg)
{
   POKE(VIDEO_MEM_1_LO, reg);
   return PEEK(VIDEO_MEM_1_VAL);
}

static void wr(unsigned char reg, unsigned char val)
{
   POKE(VIDEO_MEM_1_LO, reg);
   POKE(VIDEO_MEM_1_VAL, val);
}

// Register for the n'th value the saved program sets
static unsigned char value_reg(unsigned char n)
{
   if (n < 48) return RGB_START + (n / 3) * 4 + (n % 3);
   if (n < 96) return LUMA_START + (n - 48);
   return BLACK_LEVEL + (n - 96);
}

// Register under the cursor
static unsigned char cursor_reg(unsigned char row, unsigned char col)
{
   if (col < 3) return RGB_START + row * 4 + col;
   if (col < COL_OTHER) return LUMA_START + (col - 3) * 16 + row;
   return BLACK_LEVEL + row;
}

// Largest value for the register under the cursor
static unsigned char cursor_max(unsigned char row, unsigned char col)
{
   if (col == 4) return 255;                   // phase
   if (col == 5) return 15;                    // amplitude
   if (col == COL_OTHER && row == 1) return 15; // burst
   return 63;                                  // r,g,b,luma,black level
}

static unsigned char cursor_x(unsigned char col)
{
   if (col < 3) return 13 + col * 3;
   if (col < COL_OTHER) return 23 + (col - 3) * 3;
   return 37;
}

static void draw_screen(unsigned char model)
{
   unsigned char color;

   POKE(646,1);
   CLRSCRN;
   printf ("VIC-II Kawari Color Creator\n\n");

   switch (model) {
      case CHIP6567R8:   printf ("6567R8  "); break;
      case CHIP6567R56A: printf ("6567R56A"); break;
      case CHIP6569R3:   printf ("6569R3  "); break;
      case CHIP6569R1:   printf ("6569R1  "); break;
      default:           printf ("??????  "); break;
   }
   printf ("     R  G  B   Lu Ph Am\n");

   for (color=0; color < 16; color++) {
       POKE(646,1);
       printf ("%s ", color_name[color]);
       POKE(646,color);
       printf ("%c    %c", 18, 146);
       POKE(646,1);
       if (color == 0)
          printf ("                     BLK");
       else if (color == 1)
          printf ("                     BST");
       else if (color == 3)
          printf ("                     + inc");
       else if (color == 4)
          printf ("                     - dec");
       printf ("\n");
   }

   printf ("\n");
   printf ("S save as program    T inc text color\n");
   printf ("R revert changes     H inc brd color\n");
   printf ("N next RGB preset    G inc bg color\n");
   printf ("J composite defaults Q quit");
}

static void draw_values(unsigned char text_color)
{
   unsigned char color;
   unsigned char red, green, blue, luma, phase, amp;

   POKE(646,text_color);
   for (color=0; color < 16; color++) {
       red = rd(RGB_START + color*4);
       green = rd(RGB_START + color*4 + 1);
       blue = rd(RGB_START + color*4 + 2);
       luma = rd(LUMA_START + color);
       phase = rd(PHASE_START + color);
       amp = rd(AMPLITUDE_START + color);
       TOXY(13,SL+color);
       printf ("%02x %02x %02x  %02x %02x %02x",
               red, green, blue, luma, phase, amp);
   }
   red = rd(BLACK_LEVEL);
   TOXY(37,SL);
   printf ("%02x", red);
   red = rd(BURST_AMPLITUDE);
   TOXY(37,SL+1);
   printf ("%02x", red);
}

// Clear the help lines at the bottom and leave the cursor there
static void clear_bottom(void)
{
   unsigned char line;
   POKE(646,1);
   for (line = 20; line < 24; line++) {
      TOXY(0,line);
      printf ("                                       ");
   }
   TOXY(0,20);
}

// Read a filename. Returns its length, 0 if cancelled.
static unsigned char input_name(char *name)
{
   unsigned char len = 0;
   unsigned char key;

   for (;;) {
      printf ("%c %c%c", 18, 146, 157);   // show a cursor
      WAITKEY;
      key = r.a;
      if (key == 13) {
         printf (" ");
         break;
      } else if (key == 3) {
         len = 0;
         break;
      } else if (key == 20) {
         if (len > 0) {
            len--;
            printf (" %c%c", 157, 157);
         }
      } else if (len < MAX_NAME && key != '"' && key != ',' &&
                 key != ':' && key != '*' && key != '?' && key != '@' &&
                 ((key >= 32 && key < 96) || (key >= 193 && key <= 218))) {
         name[len++] = key;
         printf ("%c", key);
      }
   }
   name[len] = 0;
   return len;
}

// Ask for a filename and save a program that sets the current values.
static void save_program(void)
{
   char name[MAX_NAME + 1];
   char fname[MAX_NAME + 8];
   char status[40];
   unsigned char n;
   unsigned char dev;
   unsigned int len;
   int res;

   clear_bottom();
   printf ("Save program as (STOP to cancel):\n");
   if (input_name(name) == 0)
      return;

   memcpy(prg, stub, stub_size);
   len = stub_size;
   for (n = 0; n < NUM_VALUES; n++) {
      prg[len++] = value_reg(n);
      prg[len++] = rd(value_reg(n));
   }
   prg[len++] = 0;

   dev = PEEK(186);
   if (dev < 8) dev = 8;

   clear_bottom();
   printf ("Saving %s to device %d...\n", name, dev);

   sprintf (fname, "%s,p,w", name);
   status[0] = 0;
   if (cbm_open(2, dev, 2, fname) != 0) {
      res = -1;
   } else {
      res = cbm_write(2, prg, len);
      cbm_close(2);
   }

   // Ask the drive how it went
   if (cbm_open(15, dev, 15, "") == 0) {
      res = cbm_read(15, status, sizeof(status) - 1);
      cbm_close(15);
      if (res > 0) {
         status[res] = 0;
         if (status[res-1] == 13) status[res-1] = 0;
         res = (status[0] == '0' && status[1] == '0') ? 0 : -1;
      } else {
         res = -1;
      }
   } else {
      res = -1;
   }

   if (res == 0)
      printf ("Saved. LOAD and RUN it to set colors.");
   else if (status[0])
      printf ("Failed: %s", status);
   else
      printf ("Failed: device not present");

   TOXY(0,23);
   printf ("Press any key");
   WAITKEY;
}

void main_menu(void)
{
    unsigned char key;
    unsigned char row = 0;
    unsigned char col = 0;
    unsigned char n;
    unsigned char reg;
    unsigned char max;
    unsigned char v;
    unsigned char refresh_all = 1;
    unsigned char refresh_values = 1;
    unsigned char text_color = 1;
    unsigned char border;
    unsigned char background;
    unsigned char model;
    unsigned char input_state = 0;
    unsigned char input_char;
    unsigned char input_val;
    unsigned char variant[16];
    unsigned int board_int;

    border = PEEK(53280L);
    background = PEEK(53281L);

    POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_REGS_BIT);
    POKE(VIDEO_MEM_1_HI, 0);

    get_variant(variant);
    board_int = ascii_variant_to_board_int(variant);
    model = get_chip_model();

    for (n = 0; n < NUM_VALUES; n++)
       original[n] = rd(value_reg(n));

    for (;;) {
       if (refresh_all) {
          draw_screen(model);
          refresh_all = 0;
          refresh_values = 1;
       }

       if (refresh_values) {
          draw_values(text_color);
          refresh_values = 0;
       }

       reg = cursor_reg(row, col);
       max = cursor_max(row, col);
       v = rd(reg);

       // Hi-lite cursor
       POKE(646,text_color);
       TOXY(cursor_x(col),SL+row);
       if (input_state == 0) {
          printf ("%c%02x%c",18,v,146);
       } else {
          printf ("%c%c?%c",18,input_char,146);
       }

       WAITKEY;
       key = r.a;

       // Un-hi-lite cursor
       TOXY(cursor_x(col),SL+row);
       printf ("%02x",v);

       // Hex digit?
       if (key >= '0' && key <= '9')
          n = key - '0';
       else if (key >= 'a' && key <= 'f')
          n = key - 'a' + 10;
       else
          n = 255;

       if (n != 255) {
          if (input_state == 0) {
             input_char = key;
             input_val = n;
             input_state = 1;
          } else {
             v = input_val * 16 + n;
             if (v > max) v = max;
             wr(reg, v);
             refresh_values = 1;
             input_state = 0;
          }
       }
       else if (input_state == 1) {
          // Only STOP gets out of entering a value
          if (key == 3) input_state = 0;
       }
       else if (key == CRSR_DOWN) {
          if (row < (col == COL_OTHER ? 1 : 15)) row++;
       }
       else if (key == CRSR_UP)  {
          if (row > 0) row--;
       }
       else if (key == CRSR_LEFT)  {
          if (col > 0) col--;
       }
       else if (key == CRSR_RIGHT)  {
          if (col < NUM_COLS - 1) col++;
          // Only black level and burst in the last column
          if (col == COL_OTHER && row > 1) row = 0;
       }
       else if (key == '+')  {
          if (v < max) wr(reg, v + 1);
          refresh_values = 1;
       }
       else if (key == '-')  {
          if (v > 0) wr(reg, v - 1);
          refresh_values = 1;
       }
       else if (key == 'r')  {
          for (n = 0; n < NUM_VALUES; n++)
             wr(value_reg(n), original[n]);
          refresh_values = 1;
       }
       else if (key == 'n')  {
          for (n = 0; n < 48; n++)
             wr(value_reg(n), preset[preset_num][n] >> 2); // top6
          preset_num = (preset_num + 1) % NUM_PRESETS;
          refresh_values = 1;
       }
       else if (key == 'j')  {
          for (n = 0; n < 16; n++) {
             if (board_int == BOARD_REV_3T)
                wr(LUMA_START + n, luma_rev3[model][n]);
             else
                wr(LUMA_START + n, luma_rev4[model][n]);
             wr(PHASE_START + n, phase[model][n]);
             wr(AMPLITUDE_START + n, amplitude[model][n]);
          }
          wr(BLACK_LEVEL, black_levels[model]);
          wr(BURST_AMPLITUDE, burst_levels[model]);
          refresh_values = 1;
       }
       else if (key == 's')  {
          save_program();
          refresh_all = 1;
       }
       else if (key == 'q')  {
          POKE(646,1);
          CLRSCRN;
          return;
       }
       else if (key == 't')  {
          text_color = (text_color + 1) % 16;
          refresh_values = 1;
       }
       else if (key == 'h')  {
          border = (border + 1) % 16;
          POKE(53280L, border);
       }
       else if (key == 'g')  {
          background = (background + 1) % 16;
          POKE(53281L, background);
       }
    }
}

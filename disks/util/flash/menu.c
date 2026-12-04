#include <stdio.h>
#include <6502.h>
#include <peekpoke.h>
#include <conio.h>
#include <string.h>
#include <stdlib.h>

#include "util.h"
#include "kawari.h"
#include "menu.h"
#include "flash.h"

// This is the version of eeprom data we know of. If we
// encounter a version higher than this, move downward and
// apply all initializations to newly added locations until
// we reach the currently saved version.  This value needs
// to change downward whenever we add new fields we want
// to save to the eeprom (so they only get initizlied once).
// NOTE: This memory location was initialied for 0xff before
// we started verioning config schemes. That's why we count
// down instead of up.
#define MY_CFG_VERSION 0xfe

// Memory layout is
// 0x0801 : main code then heap
// 0x6000-0x7003 : 4k flash load space + checksum
// 0x7800-0x7fff : mailbox
// 0xa004 : fast loader (1334 bytes) 
// 0xc000 : teensy wedge (2816 bytes)
// 0xcfff : stack end (1k)
//
// The program should not exceed ~20k to leave at least 2k heap space,
// otherwise heap may get corrupted by flash tmp writes since it
// wants to grow upwards starting from the end of the code.
// Stack starts at 0xcfff and grows down. If Teensy wedge is not
// present, that leaves 10k of stack.  But if Teensy wedge is
// installed, only 1k stack is available.
//
// TODO: Use a different c64.cfg to change memory to this:
//
// 0x0801 : main code then heap
// 0xa000-0xb003 : 4k flash load space + checksum
// 0xb004 : fast loader (1334 bytes)
// 0xbfff : stack end (almost 2k)
// 0xc000 : teensy wedge
//
// This would allow for 36k code and 2k heap and would guarantee
// no collisions even with the teensy wedge (or other code at
// $c000) installed. This would require a custom c64.cfg file.

#define FLASH_VERSION_MAJOR 1
#define FLASH_VERSION_MINOR 4

// Use a combination of direct SPI access and bulk
// SPI write operations provided by hardware to flash
// an updated bitstream to the device.  Flash (2Mb) is
// partitioned into header + golden master at 0x000000
// while 'current' bistream is located at 0x07d000.

// These must match what the Makefile uses to fill disks
// with flash image files that have been broken up. It
// depends on the page size we used to split the bitstream
// up.
#define MAX_FILE_PER_DISK_4K 34

static struct regs r;

#define TO_EXIT 0
#define TO_CONTINUE 1
#define TO_TRY_AGAIN 2
#define TO_NOTHING 3

unsigned char smp_tmp[40];
#define SMPRINTF_1(format, arg)\
        snprintf (smp_tmp, 39, format, arg); \
	mprintf(smp_tmp);
#define SMPRINTF_2(format, arg1, arg2)\
        snprintf (smp_tmp, 39, format, arg1, arg2);\
	mprintf(smp_tmp);
#define SMPRINTF_3(format, arg1, arg2, arg3)\
        snprintf (smp_tmp, 39, format, arg1, arg2, arg3);\
	mprintf(smp_tmp);
#define SHOW_PAGE_1(format, arg)\
        snprintf (smp_tmp, 39, format, arg);\
	show_page(smp_tmp);
#define SHOW_PAGE_2(format, arg1, arg2)\
        snprintf (smp_tmp, 39, format, arg1, arg2);\
	show_page(smp_tmp);

#define SCRATCH_SIZE 32
unsigned char filename[20];
unsigned char scratch[SCRATCH_SIZE];
unsigned char use_fast_loader;

#ifdef TEENSY
unsigned char teensy_drive[5];
#endif

// Set for the mailbox build. No prompts: every error stops
// with a RESULT FAIL record.
unsigned char unattended;

// mailbox.s and hosts use the same layout.
#define MB_ADDR           0x7800
#define MB_VERSION        (MB_ADDR + 4)
#define MB_STATE          (MB_ADDR + 5)
#define MB_RESULT         (MB_ADDR + 7)
#define MB_COUNT          (MB_ADDR + 8)
#define MB_SESSION        (MB_ADDR + 9)
#define MB_OP             (MB_ADDR + 32)
#define MB_STATUS         (MB_ADDR + 33)
#define MB_EXPECT_VERSION (MB_ADDR + 36)
#define MB_EXPECT_VARIANT (MB_ADDR + 68)
#define MB_RECORDS        (MB_ADDR + 128)
#define MB_SIZE           2048
#define MB_PROTOCOL       1
#define RECORD_SIZE       120

#define MB_STATE_WAIT_START 1
#define MB_STATE_BUSY       3
#define MB_STATE_DONE       4
#define RESULT_PASS 1
#define RESULT_FAIL 2
#define REPLY_ABORT 2

// Records, the magic and the ops are ASCII bytes, which are
// unshifted PETSCII. cc65 maps a literal's capitals to $C1-$DA.
static const unsigned char mailbox_magic[4] = { 0x4b, 0x46, 0x4d, 0x42 };
#define OP_FLASH  0x46
#define OP_VERIFY 0x56

static unsigned char record[RECORD_SIZE];
static unsigned char record_len;
static unsigned char number[12];

static unsigned char fw_major;
static unsigned char fw_minor;
static unsigned char board_variant[16];
static unsigned char cfg_version;

void kernal_load(void);
#ifdef TEENSY
void teensy_load(void);
#endif
#ifdef MAILBOX
void mailbox_load(void);
#endif
void copy_6000_0000(unsigned char num_256b_pages);
void compare(void);
void __fastcall__ progress(char *text);
extern unsigned char *progress_line;
void check_6000(unsigned char num_iter);

extern unsigned char chk1;
extern unsigned char chk2;
extern unsigned char chk3;
extern unsigned char chk4;

void sys64738() {
    r.pc = (unsigned) 64738L;
    _sys(&r);
}

// Output a single character using kernel BSOUT routine.
void bsout(unsigned char c) {
    r.pc = (unsigned) 0xFFD2;
    r.a = c;
    _sys(&r);
}

// For some odd reason, the fast loader will not install
// if we use printf. So we have to build our own print
// routine based on bsout.
void mprintf(unsigned char* text) {
   int n;
   for (n=0;n<strlen(text);n++) {
       unsigned char c = text[n];
       bsout(c);
   }
}

void show_page(char *text) {
   if (unattended) progress(text); else mprintf(text);
}

void show_step(char *text) {
   if (!unattended) mprintf(text);
}

void mailbox_init(void) {
    unsigned char session = 1;

    if (memcmp((void*)MB_ADDR, mailbox_magic, 4) == 0)
       session = PEEK(MB_SESSION) + 1;
    // A host must never see the magic over a half-cleared block.
    POKE(MB_ADDR, 0);
    memset((void*)MB_ADDR, 0, MB_SIZE);
    POKE(MB_VERSION, MB_PROTOCOL);
    POKE(MB_SESSION, session);
    POKE(MB_STATE, MB_STATE_BUSY);
    memcpy((void*)MB_ADDR, mailbox_magic, 4);
}

// Record lines hold only 0-9 A-Z = . + - and spaces between
// fields, so their PETSCII and ASCII bytes are the same.
unsigned char record_byte(unsigned char c, unsigned char keep_space) {
    if (c >= 0xc1 && c <= 0xda) return c - 0x80;
    if (c >= 0x61 && c <= 0x7a) return c - 0x20;
    if ((c >= 0x30 && c <= 0x39) || (c >= 0x41 && c <= 0x5a) ||
        c == 0x3d || c == 0x2e || c == 0x2b || c == 0x2d) return c;
    if (c == 0x20 && keep_space) return c;
    return 0x2d;
}

void record_add(char *s, unsigned char keep_space) {
    while (*s && record_len < RECORD_SIZE - 1) {
       record[record_len++] = record_byte(*s++, keep_space);
    }
}

void record_begin(char *kind) {
    record_len = 0;
    record_add("KFLASH 1 ", 1);
    record_add(kind, 1);
}

void record_value(char *value) {
    record_add(" ", 1);
    record_add(value, 0);
}

void record_field(char *key, char *value) {
    record_add(" ", 1);
    record_add(key, 1);
    record_add("=", 1);
    record_add(value, 0);
}

void record_number(char *key, unsigned long value) {
    sprintf(number, "%lu", value);
    record_field(key, number);
}

void record_end(void) {
    unsigned char n;
    unsigned char c;

    record[record_len] = 0;
    memcpy((void*)(MB_RECORDS + (PEEK(MB_COUNT) & 15) * RECORD_SIZE),
           record, record_len + 1);
    POKE(MB_COUNT, PEEK(MB_COUNT) + 1);

    for (n = 0; n < record_len; n++) {
       c = record[n];
       bsout(c >= 0x41 && c <= 0x5a ? c + 0x80 : c);
    }
    bsout('\n');
}

void report_board(char *flash) {
    record_begin("BOARD");
    record_field("VARIANT", board_variant);
    sprintf(number, "%d.%d", fw_major, fw_minor);
    record_field("FW", number);
    record_field("FLASH", flash);
    sprintf(number, "%02X", cfg_version);
    record_field("CFG", number);
    record_field("LOCK", FLASH_LOCKED ? "1" : "0");
    record_end();
}

void report_stage(char *stage) {
    progress_line = 0;
    record_begin("STAGE");
    record_value(stage);
    record_end();
}

// Never returns when unattended.
void finish(unsigned char result) {
    POKE(MB_RESULT, result);
    if (unattended) {
       POKE(MB_STATE, MB_STATE_DONE);
       for (;;) ;
    }
}

void pass(void) {
    record_begin("RESULT PASS");
    record_end();
    finish(RESULT_PASS);
}

// Never returns when unattended.
void fail(char *stage, char *file, char *reason) {
    record_begin("RESULT FAIL");
    record_field("STAGE", stage);
    if (file) record_field("FILE", file);
    record_field("REASON", reason);
    record_end();
    finish(RESULT_FAIL);
}

char *file_base(void) {
    char *slash = strrchr((char*)filename, '/');
    return slash ? slash + 1 : (char*)filename;
}

char *missing_reason(void) {
#ifdef MAILBOX
    if (PEEK(MB_STATUS) == REPLY_ABORT) return "ABORT";
#endif
    return "NOTFOUND";
}

unsigned char wants_to_quit(void) {
    mprintf("q to quit, any other to try again\n");
    WAITKEY;
    if (r.a == 'q') {
        return 1;
    }
    return 0;
}

void press_any_key(int code) {
   mprintf ("\nPress any key");
   if (code == TO_CONTINUE) mprintf (" to continue.\n");
   if (code == TO_EXIT) mprintf (" to exit.\n");
   if (code == TO_TRY_AGAIN) mprintf (" try again.\n");
   if (code == TO_NOTHING) mprintf (".\n");
   WAITKEY;
}

// Read a decimal value terminated with 0x0a from memory
// starting at addr.  Advance addr to after the 0x0a and
// return the decimal value as an unsigned long.
unsigned long read_decimal(unsigned long* addr) {
    unsigned long val = 0;
    unsigned char buf[16];
    unsigned n = 0;
    unsigned t = 0;
    unsigned long base;
    unsigned digit_val;

    do {
       buf[n] = PEEK(*addr);
       if(buf[n] == 0x0a) break;
       n++;
       *addr = *addr + 1;
    } while (n < 16);
    *addr = *addr + 1;

    base = 1;
    for (t=n;t>=1;t--) {
	    digit_val = buf[t-1] - '0';
	    val = val + digit_val * base;
	    base = base * 10;
    }
    return val;
}

// Read a petscii string from addr. Advance addr
// to after the 0x0a terminator.  Max SCRATCH_SIZE char
// string will get placed in 'scratch' global var.
void read_string(unsigned long* addr) {
    unsigned n = 0;
    unsigned char c;

    scratch[0] = '\0';
    do {
       c = PEEK(*addr);
       if (c != 0x0a && n < SCRATCH_SIZE-1) {
           scratch[n++] = c;
       }
       *addr = *addr + 1;
    } while (c != 0x0a);

    if (n < SCRATCH_SIZE)
       scratch[n] = '\0';
    else
       scratch[SCRATCH_SIZE-1] = '\0';
}

// Load the fast loader into $a004
unsigned char slow_load(void) {
#if defined(TEENSY)
    r.pc = (unsigned) &teensy_load;
#elif defined(MAILBOX)
    r.pc = (unsigned) &mailbox_load;
#else
    r.pc = (unsigned) &kernal_load;
#endif
    r.x = (unsigned char)(&filename[0]);
    r.y = (unsigned)(&filename[0]) >> 8;
    r.a = (unsigned char)strlen(filename);
    _sys(&r);
    return r.x;
}

// Call the fast loader's initialization routine
void init_fast_loader(void) {
    r.pc = 40964L; // $a004
    _sys(&r);
}

// Fast load next 4k segment into $6000-$9FFF
// Return non-zero on failure to load file.
unsigned char fast_load() {
    r.pc = 40967L; // $a007
    r.x = (unsigned char)(&filename[0]);
    r.y = (unsigned)(&filename[0]) >> 8;
    _sys(&r);
    return r.a;
}

// Use the asm routine to compute the checksum
// and compare to the one stored at the end of
// the page just loaded.
// Return 0 if they are not the same.
int checksum_matches(unsigned long page_size)
{
   unsigned long location;
   unsigned long *checksum;
   unsigned long *stored_checksum;
   char c[4];
   char sc[4];

   check_6000(16); // page_size/16

   c[3] = chk1;
   c[2] = chk2;
   c[1] = chk3;
   c[0] = chk4;
   //c[0] = 0xff; // Uncomment to test forcing bad checksum path

   checksum = (unsigned long*) &c[0];

   location = 0x7000L; // $6000 + 4k

   sc[3] = PEEK(location);
   location++;
   sc[2] = PEEK(location);
   location++;
   sc[1] = PEEK(location);
   location++;
   sc[0] = PEEK(location);

   stored_checksum = (unsigned long*) &sc[0];

   return *stored_checksum == *checksum;
}

// Return
// 1 = file not found or could not be loaded
// 2 = checksum fail
unsigned char load(unsigned long page_size) {
   unsigned char ret;
   if (use_fast_loader)
      ret = fast_load();
   else
      ret = slow_load();

   if (ret == 0) {
       // File found and loaded
       if (!checksum_matches(page_size)) {
          return 2; // checksum failure
       }
   } else {
       // Could not load file
       return 1;
   }

   return 0;
}

// ret is what load() returned.
void print_load_failure(unsigned char ret) {
   if (ret == 1)
      mprintf("\nFile not found.\n");
   else
      mprintf("\nChecksum failure. Bad drive?\n");
}

// Never returns when unattended.
void fail_load(char *stage, unsigned char ret) {
   fail(stage, file_base(), ret == 1 ? missing_reason() : "CHECKSUM");
}

// Returns 1 if the user chose to quit. Never returns when unattended.
unsigned char load_failed(char *stage, unsigned char ret) {
   print_load_failure(ret);
   if (unattended || wants_to_quit()) {
      fail_load(stage, ret);
      return 1;
   }
   return 0;
}

void set_chunk_name(unsigned char abs_filenum) {
#ifdef TEENSY
   sprintf (filename,"%skawari/i%03d", teensy_drive, abs_filenum);
#else
   sprintf (filename,"i%03d", abs_filenum);
#endif
}

void fast_start(void) {
    if (use_fast_loader) {
       mprintf ("LOAD LOADER...");
       strcpy (filename,"loader");
       while (slow_load()) {
          printf ("Can't read fast loader prg\n");
          press_any_key(TO_TRY_AGAIN);
       }
       mprintf ("DONE\n\n");

       mprintf ("INIT LOADER...");
       init_fast_loader();
       mprintf ("DONE\n\n");
    }
}

// Zero indexed disk number
#if !defined(TEENSY) && !defined(MAILBOX)
void please_insert(int disk_num) {
   SMPRINTF_1("\nInsert disk #%d in drive 8.\n", disk_num + 1);
   press_any_key(TO_CONTINUE);
}
#else
void please_insert(int) { }
#endif

void upgrade_eeprom(void) {
   unsigned char current_cfg_version;
   // Switch over to EEPROM
   use_device(DEVICE_TYPE_EEPROM);
   current_cfg_version = read_byte(CFG_VERSION);
   SMPRINTF_1 ("Cfg Version %02x\n",current_cfg_version);
   // As long as the current cfg version is higher than ours...
   while (current_cfg_version > MY_CFG_VERSION) {
      //while (SAVES_LOCKED) {
      //   mprintf ("\nERROR: SAVES lock bit is enabled!\n");
      //   mprintf ("Please put back the SAVES jumper\n");
      //   mprintf ("to continue.\n\n");
      //   press_any_key(TO_TRY_AGAIN);
      //}
      if (current_cfg_version == 0xff) {
          // Bring us to 0xfe from 0xff
          // Initialize DISPLAY_FLAGS2
          write_byte(DISPLAY_FLAGS2, 0);

          // Remember to bump version
          write_byte(CFG_VERSION, current_cfg_version - 1);
      }
      current_cfg_version--;
      SMPRINTF_1 ("Cfg Version updated to %02x\n", current_cfg_version);
   }
   // Switch back to FLASH before we exit
   use_device(DEVICE_TYPE_FLASH);
}

// Should be called before begin_flash to make sure
// loading from disk is trustworthy. Unattended, it also loads
// the image's last chunk, so a set split across disks is
// refused before anything is erased.
int test_disk(long num_to_read, unsigned long page_size, long image_size) {
    unsigned char abs_filenum = 0;
    unsigned char ret;

    report_stage("TEST");
    mprintf("\nTesting drive reliability with first\n");
    mprintf("few pages. Please be patient.\n");

    while (num_to_read > 0) {
       set_chunk_name(abs_filenum);

       SHOW_PAGE_2("%ld:LOAD %s,", num_to_read, filename);

       ret = load(page_size);
       if (ret != 0) {
            print_load_failure(ret);
            fail_load("TEST", ret);
            press_any_key(TO_EXIT);
            return -1;
       }

       show_step("OK!\n");
       num_to_read -= page_size;
       abs_filenum++;
    }

    if (unattended) {
       set_chunk_name((image_size + page_size - 1) / page_size - 1);
       SHOW_PAGE_1("LAST:LOAD %s,", filename);
       ret = load(page_size);
       if (ret != 0) {
          print_load_failure(ret);
          fail_load("TEST", ret);
       }
    }
    return 0;
}

// Flash files are spread across 4 disks
// This routine erases the flash
void begin_flash(long num_to_write, unsigned long start_addr, unsigned long page_size, unsigned long num_disks) {
    unsigned long src_addr;
    unsigned char disknum;
    unsigned char filenum;
    unsigned char abs_filenum;
    unsigned int n;
    unsigned int max_file = MAX_FILE_PER_DISK_4K;
    unsigned int max_disk = num_disks - 1;
    unsigned char ret;

    // If we had chosen a start address dividible by 64k, we
    // could have used 64k page erase.  Oh well.  At least
    // the address of our multiboot image is divisible by 4k.
    report_stage("ERASE");
    mprintf ("ERASE FLASH");
    for (src_addr=start_addr;
           src_addr<(start_addr+num_to_write) && src_addr < 2097152L;
              src_addr+=4096) {
        mprintf (".");
        wren();
        erase_4k(src_addr);
    }
    mprintf ("DONE\n\n");

    filenum = 0;
    abs_filenum = 0;
    disknum = 0;

    report_stage("WRITE");
    while (num_to_write > 0) {
       set_chunk_name(abs_filenum);

       while (1)
       {
            SHOW_PAGE_2("%ld:READ %s,", num_to_write, filename);
            ret = load(page_size);
            if (ret == 0) break;
            if (load_failed("WRITE", ret))
               return;
       }

       show_step ("COPY,");

       // Pad remaining bytes
       if (num_to_write < page_size) {
           for (n=num_to_write; n < page_size; n++) {
              POKE(0x6000L+n, 0xff);
           }
       }

       // Transfer $6000 - $9fff into video memory @ $0000
       copy_6000_0000(16); // page_size / 256

       // Tell kawari to flash it from vmem 0x0000 to the flash address
       POKE(VIDEO_MEM_FLAGS, 0);
       POKE(VIDEO_MEM_1_IDX,(start_addr >> 16) & 0xff);
       POKE(VIDEO_MEM_1_HI,(start_addr >> 8) & 0xff);
       POKE(VIDEO_MEM_1_LO,(start_addr & 0xff));
       POKE(VIDEO_MEM_2_HI, 0);
       POKE(VIDEO_MEM_2_LO, 0);
       show_step ("FLASH,");
       POKE(SPI_REG, FLASH_BULK_OP | FLASH_BULK_WRITE);

       // Wait for flash to be done and verified
       show_step ("VERIFY,");
       if (wait_verify()) {
          mprintf("\nVERIFY ERROR\nRESTART FLASH TO TRY AGAIN.");
          fail("WRITE", file_base(), "VERIFY");
          break;
       } else {
          show_step ("OK\n");
          start_addr += page_size;
          num_to_write -= page_size;

          abs_filenum++;
          filenum++;
          if (disknum < max_disk && filenum == max_file) {
	      filenum = 0;
	      disknum++;
              please_insert(disknum);
          }
       }
    }
    if (unattended) return;
    if (num_to_write <= 0) pass();
    mprintf ("\nDone\n");
    press_any_key(TO_NOTHING);
}

void begin_verify(long num_to_read, unsigned long start_addr, unsigned long page_size, unsigned long num_disks) {
    unsigned char disknum;
    unsigned char filenum;
    unsigned char abs_filenum;
    unsigned int n;
    unsigned int max_file = MAX_FILE_PER_DISK_4K;
    unsigned int max_disk = num_disks - 1;
    unsigned char ret;

    filenum = 0;
    abs_filenum = 0;
    disknum = 0;

    report_stage("VERIFY");
    please_insert(disknum);

    while (num_to_read > 0) {
       set_chunk_name(abs_filenum);

       while (1)
       {
            SHOW_PAGE_2("%ld:READ %s,", num_to_read, filename);
            ret = load(page_size);
            if (ret == 0) break;
            if (load_failed("VERIFY", ret))
               return;
       }

       // Tell kawari to read from flash to 0x0000
       POKE(VIDEO_MEM_FLAGS, 0);
       POKE(VIDEO_MEM_1_IDX,(start_addr >> 16) & 0xff);
       POKE(VIDEO_MEM_1_HI,(start_addr >> 8) & 0xff);
       POKE(VIDEO_MEM_1_LO,(start_addr & 0xff));
       POKE(VIDEO_MEM_2_HI, 0);
       POKE(VIDEO_MEM_2_LO, 0);
       show_step ("READ FLASH,");
       POKE(SPI_REG, FLASH_BULK_OP | FLASH_BULK_READ);

       // Just wait for busy to be done, don't check verify bit.
       wait_verify();

       // Wait for flash to be done and verified
       show_step ("VERIFY,");

       // Set the number of bytes to compare
       // vmem 0x0000 with mem 0x6000
       n = num_to_read >= page_size ? page_size : num_to_read;

// For testing in sim
//copy_6000_0000(16); // page_size / 256

       POKE(0xfe,(n >> 8) & 0xff);
       POKE(0xfd,(n & 0xff));

       compare();

       if (PEEK(0xfd) == 0) {
          show_step ("OK\n");
          start_addr += page_size;
          num_to_read -= page_size;
          abs_filenum++;
          filenum++;
          if (disknum < max_disk && filenum == max_file) {
	     filenum = 0;
	     disknum++;
             please_insert(disknum);
          }
       } else {
	  SMPRINTF_1("FAIL @%d\n",
             PEEK(VIDEO_MEM_1_LO) + PEEK(VIDEO_MEM_1_HI) * 256);
          break;
       }
    }
    if (PEEK(0xfd) == 0) {
       mprintf ("FINISHED\n");
       pass();
    } else {
       mprintf ("VERIFY FAILED\n");
       fail("VERIFY", file_base(), "VERIFY");
    }

    press_any_key(TO_NOTHING);
}

void main_menu(void)
{
    unsigned long page_size;
    unsigned long num_disks;
    long num_to_write;
    unsigned long start_addr;
    unsigned long tmp_addr;
    unsigned int current_board_int;
    unsigned int image_board_int;
    unsigned char skip_reliability_test = 0;
    unsigned char image_name[SCRATCH_SIZE];
    unsigned char image_version[SCRATCH_SIZE];
    unsigned char image_variant[SCRATCH_SIZE];
    char *flash_name;

    clrscr();
    mailbox_init();

    mprintf ("VIC-II Kawari Update Util\n\n");

    SMPRINTF_2 ("Update Util Version: %d.%d\n",
        FLASH_VERSION_MAJOR, FLASH_VERSION_MINOR);
    record_begin("UTIL");
    sprintf(number, "%d.%d", FLASH_VERSION_MAJOR, FLASH_VERSION_MINOR);
    record_value(number);
    record_end();

    // Turn on regs overlay to get version
    POKE(VIDEO_MEM_FLAGS, VMEM_FLAG_REGS_BIT);
    fw_major = get_version_major();
    fw_minor = get_version_minor();
    get_variant(board_variant);
    cfg_version = get_cfg_version();
    POKE(VIDEO_MEM_FLAGS, 0);

    SMPRINTF_2 ("Current Firmware Version: %d.%d\n",
        fw_major, fw_minor);
    SMPRINTF_1 ("Current Variant: %s\n", board_variant);
    mprintf ("\n");

#ifdef MAILBOX
    unattended = 1;
#endif

    if (!unattended) {
    //        ----------------------------------------
    mprintf ("This utility will flash an update to\n");
    mprintf ("your VICII-Kawari. Do not turn off the\n");
    mprintf ("machine until the update is complete.\n");
    mprintf ("When using the fast loader, the garbage\n");
    mprintf ("at the top of the screen is normal. If\n");
    mprintf ("you have your own fast loader cartridge\n");
    mprintf ("select N when prompted.\n\n");
    mprintf ("IMPORTANT: If you are using using a\n");
    mprintf ("Pi1541, you MUST add ALL disks to your\n");
    mprintf ("queue in advance. If you fail to load\n");
    mprintf ("the next disk, don't turn off the\n");
    mprintf ("machine. Soft reset and try again.\n");
    mprintf ("Please turn OFF the GraphIEC feature.\n");

    press_any_key(TO_CONTINUE);
    }

    // Activate SPI reg.
    POKE(SPI_REG, 83);
    POKE(SPI_REG, 80);
    POKE(SPI_REG, 73);

    use_device(DEVICE_TYPE_FLASH);

    flash_name = "NONE";
    current_board_int = ascii_variant_to_board_int(board_variant);
    if (current_board_int != BOARD_SIM) {
      // Identify flash device
      for (;;) {
        mprintf ("\nIdentifying flash...");
        read_device();
        SMPRINTF_2 ("MID=%02x DID=%02x\n", data_in[0], data_in[1]);

        if (FLASH_LOCKED) {
           mprintf ("\nERROR: FLASH lock bit is enabled!\n");
           mprintf ("SPI functions are not available.\n");
           mprintf ("Please remove FLASH lock jumper\n");
           mprintf ("to continue.\n\n");
        }

        flash_name = 0;
        if (data_in[0] == 0xef) {
           mprintf ("WinBond: ");
           if (data_in[1] == 0x14) flash_name = "W25Q16";
           else if (data_in[1] == 0x15) flash_name = "W25Q32";
           mprintf (flash_name ? flash_name : "UNKNOWN");
           mprintf ("\n");
        } else {
           mprintf ("UNKNOWN FLASH\n");
        }

        if (unattended && (FLASH_LOCKED || !flash_name)) {
           report_board(flash_name ? flash_name : "UNKNOWN");
           fail("BOARD", 0, FLASH_LOCKED ? "LOCKED" : "NOFLASH");
        }
        if (flash_name) break;
        press_any_key(TO_TRY_AGAIN);
      }
    }
    report_board(flash_name);

#ifdef MAILBOX
    POKE(MB_STATE, MB_STATE_WAIT_START);
    while (PEEK(MB_OP) == 0) ;
    POKE(MB_STATE, MB_STATE_BUSY);
#endif

    please_insert(0);

#ifdef TEENSY
    mprintf ("\nFiles must be in root 'kawari' dir\n");
    do {
       mprintf ("Are files on SD: or USB: (S/u)?");
       WAITKEY;
       if (r.a == 'u') sprintf (teensy_drive,"usb:");
       else sprintf (teensy_drive,"sd:");

       SMPRINTF_1("\nREAD Teensy %skawari/info\n", teensy_drive);
       strcpy (filename, teensy_drive);
       strcat (filename, "kawari/info");
       if (slow_load()) {
          printf ("Can't read info file.\n");
          continue;
       }
       break;
    } while (1);
#else
    mprintf ("\nREAD IMAGE INFO\n");
    strcpy (filename,"info");
    while (slow_load()) {
       printf ("Can't read info file.\n");
       if (unattended) fail("INFO", file_base(), missing_reason());
       press_any_key(TO_TRY_AGAIN);
    }
#endif

    // Info is now at $a004
    tmp_addr=0xa004;

    read_string(&tmp_addr);
    SMPRINTF_1 ("Image name   :%s\n", scratch);
    strcpy (image_name, scratch);
    read_string(&tmp_addr);
    SMPRINTF_1 ("Image version:%s\n", scratch);
    strcpy (image_version, scratch);
    num_to_write = read_decimal(&tmp_addr);
    SMPRINTF_1 ("Size         :%ld bytes\n", num_to_write);
    start_addr = read_decimal(&tmp_addr);
    SMPRINTF_1 ("Start Address:%lx \n", start_addr);
    read_string(&tmp_addr);
    SMPRINTF_1 ("Variant      :%s \n", scratch);
    strcpy (image_variant, scratch);
    image_board_int = ascii_variant_to_board_int(scratch);
    page_size = read_decimal(&tmp_addr);
    SMPRINTF_1 ("Page Size    :%ld \n", page_size);
    num_disks = read_decimal(&tmp_addr);
    SMPRINTF_1 ("Num Disks    :%ld \n", num_disks);

    record_begin("IMAGE");
    record_field("NAME", image_name);
    record_field("VER", image_version);
    record_field("VARIANT", image_variant);
    record_number("SIZE", num_to_write);
    record_number("START", start_addr);
    record_end();

    if (page_size != 4096) {
       mprintf ("\nERROR: Invalid page size\n");
       fail("INFO", 0, "PAGESIZE");
       exit(0);
    }

    // Check variant matches
    if (image_board_int != current_board_int) {
       mprintf ("\nERROR: This flash image does NOT\n");
       mprintf ("match the board. The image is likely\n");
       mprintf ("incompatible with this board. If you\n");
       mprintf ("think this in an error, you will have\n");
       mprintf ("to manually override the info file.\n");
       if (current_board_int != BOARD_SIM)
       {
          fail("INFO", 0, "VARIANT");
          exit(0);
       }
    }

#ifdef MAILBOX
    if (PEEK(MB_EXPECT_VERSION) &&
        strcmp((char*)MB_EXPECT_VERSION, image_version) != 0)
       fail("INFO", 0, "VERSION");
    if (PEEK(MB_EXPECT_VARIANT) &&
        strcmp((char*)MB_EXPECT_VARIANT, image_variant) != 0)
       fail("INFO", 0, "VARIANT");
#endif

    use_fast_loader = 0;
#if !defined(TEENSY) && !defined(MAILBOX)
    mprintf ("\nUse fast loader (Y/n) ?");
    use_fast_loader = 1;
    for (;;) {
       WAITKEY;
       if (r.a == 'y' || r.a == 0x0a) break;
       if (r.a == 'n') { use_fast_loader = 0; break; }
    }

    if (use_fast_loader)
       mprintf ("Y\n\n");
    else
       mprintf ("N\n\n");

    fast_start();
#elif defined(TEENSY)
    mprintf ("\nNOTE: TeensyROM 0.6.7 or newer required\n");
    press_any_key(TO_CONTINUE);
#endif

    if (unattended) {
       if (PEEK(MB_OP) == OP_FLASH) {
          test_disk(32768L, page_size, num_to_write);
          upgrade_eeprom();
          begin_flash(num_to_write, start_addr, page_size, num_disks);
       } else if (PEEK(MB_OP) != OP_VERIFY) {
          fail("INFO", 0, "OP");
       }
       begin_verify(num_to_write, start_addr, page_size, num_disks);
    }

    for (;;) {
       mprintf ("\n");
       if (skip_reliability_test) {
          mprintf ("T - Enable drive reliability test\n");
       } else {
          mprintf ("T - Skip drive reliability test\n");
       }
#if !defined(TEENSY) && !defined(MAILBOX)
       if (use_fast_loader) {
          mprintf ("D - Disable fastloader\n");
       } else {
          mprintf ("E - Enable fastloader\n");
       }
#endif
       mprintf ("F - Perform flash\n");
       mprintf ("V - Perform verify\n");
       mprintf ("R - Reset\n");
       WAITKEY;
       if (r.a == 'f') {
          // Test 8 pages
          if (!skip_reliability_test && test_disk(32768L, page_size, num_to_write) != 0) {
             mprintf ("Drive reliability check failed!\n");
             if (use_fast_loader) {
                mprintf ("Try turning off the fast loader.\n");
             }
             mprintf ("Aborting flash!\n");
             press_any_key(TO_NOTHING);
             continue;
          }
          upgrade_eeprom();
          begin_flash(num_to_write, start_addr, page_size, num_disks);
       } else if (r.a == 'v') {
          begin_verify(num_to_write, start_addr, page_size, num_disks);
       }
#if !defined(TEENSY) && !defined(MAILBOX)
       else if (use_fast_loader && r.a == 'd') {
          use_fast_loader = 0;
       } else if (!use_fast_loader && r.a == 'e') {
          use_fast_loader = 1;
          fast_start();
       }
#endif
       else if (r.a == 'r') {
          mprintf ("\nConfirm reset? (y/N)");
          WAITKEY;
          if (r.a == 'y') sys64738();
          mprintf ("\n");
       } else if (r.a == 't') {
          skip_reliability_test = 1 - skip_reliability_test;
       }
       //else if (r.a == 'q') {
       //   break;
       //}
    }
}

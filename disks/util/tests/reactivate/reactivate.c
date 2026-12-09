// Verifies that the Kawari extra registers can be re-activated after
// they have been deactivated (PR #49).
//
// Before the fix, a successful "VIC2" unlock left the activation
// counter at 3 and "V" only advanced it from 0. After a deactivate
// (bit 7 written to $D03F) the next "VIC2" was ignored, so the next
// program's enable_kawari() reported "kawari not detected". An
// aborted partial sequence ("VI", "VIC") had the same effect.
//
// Every case starts from the state a real program leaves behind: the
// registers are unlocked with "VIC2" and then deactivated with a
// single write of $80. Nothing else is written to $D03F in between,
// because any other byte would reset the activation counter and hide
// the bug.
//
// While locked, $D03F reads $FF. While unlocked, bit 7 reads 0.
#include <stdio.h>
#include <peekpoke.h>

#include "util.h"
#include "kawari.h"

#define FLAG_DISABLE 128

// The activation bytes are ASCII. They are spelled out as numbers
// because cc65 translates character and string literals to PETSCII
// ('V' would become $D6).
#define K_V 86
#define K_I 73
#define K_C 67
#define K_2 50
#define K_X 88   // any byte that is not part of the sequence
#define VIC2 K_V, K_I, K_C, K_2
#define LOCKED_VALUE 0xff

// Deactivate/activate cycles for the back to back case
#define NUM_CYCLES 10

struct test {
    const char *name;
    unsigned char seq[8];    // written to $D03F after the deactivate,
                             // zero terminated
    unsigned char unlocks;   // expected state afterwards
};

static const unsigned char vic2[] = { VIC2, 0 };

static const struct test tests[] = {
    // The bug as reported
    { "vic2 after deactivate",  { VIC2 },                    1 },
    // Aborted partial sequences followed by one full sequence
    { "v then vic2",            { K_V, VIC2 },               1 },
    { "vi then vic2",           { K_V, K_I, VIC2 },          1 },
    { "vic then vic2",          { K_V, K_I, K_C, VIC2 },     1 },
    { "vic2 after junk",        { K_X, VIC2 },               1 },
    // Still needs the last four writes to be V,I,C,2
    { "v only",                 { K_V },                     0 },
    { "vic only",               { K_V, K_I, K_C },           0 },
    { "ic2 (no v)",             { K_I, K_C, K_2 },           0 },
    // The counter is still 3 from the unlock before the deactivate,
    // so this one catches a counter that is never cleared.
    { "2 only",                 { K_2 },                     0 },
    { "vxic2",                  { K_V, K_X, K_I, K_C, K_2 }, 0 },
    { "vixc2",                  { K_V, K_I, K_X, K_C, K_2 }, 0 },
    { "vicx2",                  { K_V, K_I, K_C, K_X, K_2 }, 0 },
    { "viic2",                  { K_V, K_I, K_I, K_C, K_2 }, 0 },
    { "vicc2",                  { K_V, K_I, K_C, K_C, K_2 }, 0 },
    { "vi2",                    { K_V, K_I, K_2 },           0 },
};

#define NUM_TESTS (sizeof(tests) / sizeof(tests[0]))

static unsigned char is_unlocked(void)
{
    return PEEK(VIDEO_MEM_FLAGS) != LOCKED_VALUE;
}

static void write_seq(const unsigned char *seq)
{
    while (*seq) {
        POKE(VIDEO_MEM_FLAGS, *seq);
        ++seq;
    }
}

// Unlock by whatever means necessary. Firmware without the fix needs
// the sequence twice after a deactivate, so allow that here. This is
// setup, not the thing under test.
static unsigned char force_unlock(void)
{
    unsigned char i;
    for (i = 0; i < 2; i++) {
        if (is_unlocked())
            return 1;
        write_seq(vic2);
    }
    return is_unlocked();
}

// Leaves the registers locked exactly as a program that deactivates
// on exit would: one successful unlock, then a single $80.
static unsigned char unlock_then_deactivate(void)
{
    if (!force_unlock())
        return 0;
    POKE(VIDEO_MEM_FLAGS, FLAG_DISABLE);
    return !is_unlocked();
}

void main(void)
{
    unsigned char i;
    unsigned char got;
    unsigned char failed = 0;

    CLRSCRN;
    printf ("kawari re-activation test\n\n");

    if (!force_unlock()) {
        printf ("kawari not detected\n");
        printf ("(or extensions lock jumper is set)\n");
        return;
    }

    if (!unlock_then_deactivate()) {
        // Older Kawari-VICE builds used bit 7 as an emulator escape
        // instead of a deactivate.
        printf ("deactivate had no effect\n");
        printf ("(old kawari-vice build?)\n");
        POKE(VIDEO_MEM_FLAGS, 0);
        return;
    }

    for (i = 0; i < NUM_TESTS; i++) {
        if (!unlock_then_deactivate()) {
            printf ("%-22s setup failed\n", tests[i].name);
            failed++;
            continue;
        }
        write_seq(tests[i].seq);
        got = is_unlocked();
        printf ("%-22s %-8s %s\n", tests[i].name,
                got ? "unlocked" : "locked",
                got == tests[i].unlocks ? "ok" : "fail");
        if (got != tests[i].unlocks)
            failed++;
    }

    // Many deactivate/activate cycles in a row, one "VIC2" each
    got = 0;
    force_unlock();
    for (i = 0; i < NUM_CYCLES; i++) {
        POKE(VIDEO_MEM_FLAGS, FLAG_DISABLE);
        if (is_unlocked())
            break;
        write_seq(vic2);
        if (!is_unlocked())
            break;
        got++;
    }
    printf ("%-22s %2d/%-5d %s\n", "repeated cycles", got, NUM_CYCLES,
            got == NUM_CYCLES ? "ok" : "fail");
    if (got != NUM_CYCLES)
        failed++;

    // Finally, what the next program would do
    force_unlock();
    POKE(VIDEO_MEM_FLAGS, FLAG_DISABLE);
    got = enable_kawari();
    printf ("%-22s %-8s %s\n", "enable_kawari()",
            got ? "unlocked" : "locked", got ? "ok" : "fail");
    if (!got)
        failed++;

    // Leave the extra registers enabled with flags cleared
    if (force_unlock())
        POKE(VIDEO_MEM_FLAGS, 0);

    if (failed)
        printf ("\n%d failed\n", failed);
    else
        printf ("\nall passed\n");
}

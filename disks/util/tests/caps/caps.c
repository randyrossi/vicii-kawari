// Prints the state of each capability bit reported by the
// CAP_LO (0x87) and CAP_HI (0x88) extra registers. Nothing is
// compared against expected values.
#include <stdio.h>
#include <peekpoke.h>

#include "util.h"
#include "kawari.h"

struct cap {
    const char *name;
    unsigned short mask;
};

// CAP_HI bits are shifted up 8 to match get_capability_bits()
static const struct cap caps[] = {
    { "cap_rgb_bit",         CAP_RGB_BIT },
    { "cap_dvi_bit",         CAP_DVI_BIT },
    { "cap_comp_bit",        CAP_COMP_BIT },
    { "cap_config_rgb_bit",  CAP_CONFIG_RGB_BIT },
    { "cap_config_luma_bit", CAP_CONFIG_LUMA_BIT },
    { "cap_persist_bit",     CAP_PERSIST_BIT },
    { "cap_hires_bit",       CAP_HIRES_BIT },
    { "cap_coproc_bit",      CAP_COPROC_BIT << 8 },
    { "cap_enh_sprites_bit", CAP_ENH_SPRITES_BIT << 8 },
};

#define NUM_CAPS (sizeof(caps) / sizeof(caps[0]))

void main(void)
{
    unsigned short bits;
    unsigned char i;
    unsigned char saved_flags;

    if (!enable_kawari()) {
        printf ("kawari not detected\n");
        return;
    }

    CLRSCRN;
    printf ("vic-ii kawari capability bits\n\n");

    // Extra registers overlay must be visible to read CAP_LO/HI
    saved_flags = PEEK(VIDEO_MEM_FLAGS);
    POKE(VIDEO_MEM_FLAGS, saved_flags | VMEM_FLAG_REGS_BIT);
    bits = get_capability_bits();
    POKE(VIDEO_MEM_FLAGS, saved_flags);

    printf ("ext_reg_cap_lo ($87) = $%02x\n", bits & 0xff);
    printf ("ext_reg_cap_hi ($88) = $%02x\n\n", bits >> 8);

    for (i = 0; i < NUM_CAPS; i++) {
        printf ("%-20s %s\n", caps[i].name,
                (bits & caps[i].mask) ? "true" : "false");
    }
}

#include <janus.h>

static volatile unsigned ticks;

static void sample(void *unused)
{
    (void)unused;
    ++ticks;
    smpc_peripheral_intback_issue();
}

void user_init(void)
{
    smpc_peripheral_init();
    vdp_sync_vblank_out_set(sample, NULL);
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,
        VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1fffe), RGB1555(1, 2, 4, 9));
    vdp2_tvmd_display_set();
}

void main(void)
{
    smpc_peripheral_digital_t pad = {0};
    unsigned presses = 0;
    bool held = false;
    dbgio_init();
    dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
    dbgio_dev_font_load();
    for (;;) {
        smpc_peripheral_process();
        smpc_peripheral_digital_port(1, &pad);
        bool down = pad.connected && pad.pressed.button.start;
        if (down && !held) ++presses;
        held = down;
        dbgio_printf("\x1b[8;7HKC    /    SATURN PROBE\x1b[11;7HVBLANK   %u   \x1b[13;7HSTART    %u   ", ticks, presses);
        dbgio_puts(presses & 1 ? "\x1b[16;7H[ ]===========[#]" : "\x1b[16;7H[#]===========[ ]");
        dbgio_flush();
        vdp2_sync();
        vdp2_sync_wait();
    }
}

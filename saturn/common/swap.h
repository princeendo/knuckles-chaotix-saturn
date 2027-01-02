/* Changes between the game and the special stage, which both want nearly all memory. Each starts from the disc like after power on, and what has to
   last lies at a fixed place in low work RAM meanwhile. */
#pragma once
#include <janus.h>
#include <stdint.h>
#include <string.h>
#include "special.h"
enum { TO_SPECIAL = 0x4B435331, TO_GAME = 0x4B435332 };
struct kept {
    uint32_t magic;                                     /* whose turn it is */
    struct special special;
    uint32_t passed, tiles, frame, crc, result[32];     /* the last three for the checks */
    uint8_t saved[512], colours[512], held[4];          /* held: the pads, read once more before the next frame */
};
/* Parts as in a program. The game's start clears all memory but its .data, so they go to places in there together with the program. */
struct handover {
    uint32_t kept_at, kept_bytes;
    struct kept kept;
    uint32_t ram_at, ram_bytes;
    uint8_t ram[65536];
    uint32_t end[2];
};
#define HANDOVER ((struct handover *)0x002E8000)        /* in the buffers of both programs, above the program to be started */
enum { SWAP_CODE = 0x002FFC00, SWAP_BYTES = 256 };      /* more than swap_go has with its constants */
_Static_assert(0x002E8000 + sizeof(struct handover) <= SWAP_CODE, "low work RAM");

/* A program made by image() in tools/disc.py: start, bytes, then place, bytes and data of each part, and 0 bytes at the end. Lies in low work RAM.
   This routine is copied there too, because all of high work RAM may be written, and calls nothing. Janus puts code there by itself only from
   LWRAM.BIN, and a disc has one of them, the game's. */
__attribute__((noreturn, noinline, used, aligned(16))) static void swap_go(const uint32_t *p, const uint32_t *more)
{
    uint32_t start = p[0];
    for (uint32_t *to = (uint32_t *)start, *end = (uint32_t *)(start + p[1]); to < end; to++) { *to = 0; __asm__ volatile("" : : : "memory"); }
    for (p += 2; p; p = more, more = 0)
        while (p[1]) {
            uint32_t *to = (uint32_t *)p[0], n = p[1] / 4;
            for (p += 2; n; n--) { *to++ = *p++; __asm__ volatile("" : : : "memory"); }
        }
    *(volatile uint8_t *)0xFFFFFE92 = 0x11;             /* cache empty and on */
    __asm__ volatile("jmp @%0\nnop" : : "r"(start));
    for (;;) ;
}
__attribute__((noreturn)) static void swap_run(const void *program, const void *more)
{
    smpc_peripheral_process();
    cpu_intc_mask_set(15);
    smpc_smc_sshoff_call();
    scu_ic_mask_set(SCU_IC_MASK_ALL);
    *(volatile uint32_t *)0x25FE0098 = 0;               /* no timers, nothing waiting, and no handler of the old program */
    *(volatile uint32_t *)0x25FE00A4 = 0;
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_SPRITE_END);
    scu_ic_ihr_clear(SCU_IC_INTERRUPT_TIMER_0);
    *(volatile uint8_t *)0xFFFFFE10 = 1;                /* no interrupts of the timers */
    *(volatile uint16_t *)0xFFFFFE80 = 0xA500;
    *(volatile uint16_t *)0xFFFFFF48 = *(volatile uint16_t *)0xFFFFFF68 = 0;     /* Janus watches the end of its stack with the break controller. The copy writes there */
    *(volatile uint32_t *)0xFFFFFF78 = 0;
    memcpy((void *)SWAP_CODE, (const void *)swap_go, SWAP_BYTES);
    cpu_cache_purge();
    register const void *from __asm__("r4") = program, *then __asm__("r5") = more;
    __asm__ volatile("mov %2,r15\njmp @%3\nnop" : : "r"(from), "r"(then), "r"(0x06004000), "r"(SWAP_CODE));
    for (;;) ;
}

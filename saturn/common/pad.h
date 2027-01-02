/* A pad in the game's bit order, as at FFC13C: Start A C B Right Left Down Up */
#include <janus.h>
#include <stdint.h>
static inline uint8_t pad(uint8_t port)
{
    smpc_peripheral_digital_t d = {0};
    smpc_peripheral_digital_port(port, &d);
    if (!d.connected) return 0;
    return d.pressed.button.start << 7 | d.pressed.button.a << 6 | d.pressed.button.c << 5 | d.pressed.button.b << 4
        | d.pressed.button.right << 3 | d.pressed.button.left << 2 | d.pressed.button.down << 1 | d.pressed.button.up;
}

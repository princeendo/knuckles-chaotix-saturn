void daylight_set(unsigned phase);

static void daylight_tick(int active)
{
    static unsigned elapsed, previous, held, manual;
    unsigned now = fields, delta = now - previous;
    previous = now;
    if (!active) {
        elapsed = held = manual = 0;
        daylight_set(0);
        return;
    }
    smpc_peripheral_digital_t d = {0};
    smpc_peripheral_digital_port(1, &d);
    unsigned keys = d.connected ? d.pressed.button.l + 2*d.pressed.button.r : 0;
    unsigned edge = keys & ~held;
    held = keys;
    unsigned hz = result.pal ? 50 : 60;
    if (edge & 1) elapsed = manual = 0;
    else if (edge & 2) manual = manual == 3 ? 1 : manual+1;
    else if (!manual) elapsed = (elapsed + delta) % (32*hz);
    /* Four eight-second legs, each starting with a two-second hold. */
    unsigned leg = elapsed / (8*hz), step = elapsed - leg*8*hz;
    unsigned t = step <= 2*hz ? 0 : (step - 2*hz)*256/(6*hz);
    unsigned phase = leg < 2 ? leg*256+t : (4-leg)*256-t;
    daylight_set(manual ? (manual-1)*256 : phase);
}
void daylight_flush(void);

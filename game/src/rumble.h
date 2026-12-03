/* Xbox rumble to Switch HD rumble. The title's XInputSetState carries two
 * motor speeds (XINPUT_RUMBLE, 0-65535): left is the heavy low-frequency motor,
 * right the light high-frequency one. A Switch actuator takes a low and a high
 * band, each an amplitude (0-1) at a frequency, so the left motor drives the
 * low band and the right motor the high band, on both actuators of the
 * controller. The frequencies are the actuator's resonant pair; how strong it
 * feels next to an Xbox pad is a matter of taste, hence MANHUNT_RUMBLE
 * (0 = off, 1-100 = percent of full amplitude, default 100). Pure logic so it
 * runs on the host; pad_switch.c sends the result. */
#ifndef MANHUNT_RUMBLE_H
#define MANHUNT_RUMBLE_H

#include <stdint.h>
#include <stdlib.h>

#define MANHUNT_RUMBLE_FREQ_LOW  160.0f
#define MANHUNT_RUMBLE_FREQ_HIGH 320.0f

typedef struct {
    float amp_low, freq_low, amp_high, freq_high;
} ManhuntRumble;

/* MANHUNT_RUMBLE value to a percentage: unset gives 100, garbage or <= 0 gives 0. */
static inline int manhunt_rumble_percent(const char *e)
{
    int v;
    if (!e || !*e)
        return 100;
    v = atoi(e);
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    return v;
}

static inline ManhuntRumble manhunt_rumble_map(uint16_t left, uint16_t right, int percent)
{
    ManhuntRumble r;
    r.amp_low = (float)left / 65535.0f * (float)percent / 100.0f;
    r.freq_low = MANHUNT_RUMBLE_FREQ_LOW;
    r.amp_high = (float)right / 65535.0f * (float)percent / 100.0f;
    r.freq_high = MANHUNT_RUMBLE_FREQ_HIGH;
    return r;
}

#endif

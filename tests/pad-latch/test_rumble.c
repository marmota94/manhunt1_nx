/* Rumble: the motor-speed mapping (game/src/rumble.h) and the real
 * manhunt_pad_rumble in game/src/pad_switch.c against the libnx stand-in.
 * Left motor drives the low band, right the high band; the value goes only to
 * the controller style that is connected; a repeated value is not resent;
 * MANHUNT_RUMBLE scales or turns it off. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stub/switch.h"
#include "../../game/src/pad.h"
#include "../../game/src/rumble.h"

volatile u64 g_test_buttons;
int manhunt_pad_script(ManhuntPad *out) { (void)out; return 0; }
void manhunt_quit_request(void) { }

static int fails;
#define CHECK(cond, msg) do { if (cond) printf("PASS: %s\n", msg); else { printf("FAIL: %s\n", msg); fails++; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-4f)

static void mapping(void)
{
    ManhuntRumble r = manhunt_rumble_map(65535, 0, 100);
    CHECK(NEAR(r.amp_low, 1.0f) && NEAR(r.amp_high, 0.0f), "map: full left motor is full low band only");
    r = manhunt_rumble_map(0, 32768, 100);
    CHECK(NEAR(r.amp_low, 0.0f) && NEAR(r.amp_high, 32768.0f / 65535.0f), "map: half right motor is half high band");
    r = manhunt_rumble_map(65535, 65535, 50);
    CHECK(NEAR(r.amp_low, 0.5f) && NEAR(r.amp_high, 0.5f), "map: 50% scales both bands");
    CHECK(NEAR(r.freq_low, MANHUNT_RUMBLE_FREQ_LOW) && NEAR(r.freq_high, MANHUNT_RUMBLE_FREQ_HIGH), "map: fixed band frequencies");
    CHECK(manhunt_rumble_percent(NULL) == 100 && manhunt_rumble_percent("") == 100, "percent: unset is 100");
    CHECK(manhunt_rumble_percent("0") == 0 && manhunt_rumble_percent("-5") == 0, "percent: 0 and negative are off");
    CHECK(manhunt_rumble_percent("250") == 100 && manhunt_rumble_percent("40") == 40, "percent: clamped to 100");
}

int main(void)
{
    mapping();

    if (getenv("TEST_RUMBLE"))
        setenv("MANHUNT_RUMBLE", getenv("TEST_RUMBLE"), 1);
    else
        unsetenv("MANHUNT_RUMBLE");
    const int off = getenv("TEST_RUMBLE") && atoi(getenv("TEST_RUMBLE")) == 0;

    g_test_style_handheld = HidNpadStyleTag_NpadHandheld;
    manhunt_pad_rumble(65535, 0);
    if (off) {
        CHECK(g_test_vib_sends == 0, "MANHUNT_RUMBLE=0: nothing is sent");
        return fails ? 1 : 0;
    }
    CHECK(g_test_vib_sends == 1 && g_test_vib_last_style == HidNpadStyleTag_NpadHandheld,
          "handheld: sent once, to the handheld handles");
    CHECK(NEAR(g_test_vib_last.amp_low, 1.0f) && NEAR(g_test_vib_last.amp_high, 0.0f), "handheld: left motor in the low band");

    manhunt_pad_rumble(65535, 0);
    CHECK(g_test_vib_sends == 1, "a repeated value is not resent");

    g_test_style_handheld = 0;
    g_test_style_no1 = HidNpadStyleTag_NpadFullKey;
    manhunt_pad_rumble(0, 0);
    CHECK(g_test_vib_sends == 2 && g_test_vib_last_style == HidNpadStyleTag_NpadFullKey,
          "pro controller: the stop goes to the full-key handles");
    CHECK(NEAR(g_test_vib_last.amp_low, 0.0f) && NEAR(g_test_vib_last.amp_high, 0.0f), "stop: both bands at zero");

    g_test_style_no1 = HidNpadStyleTag_NpadJoyDual;
    manhunt_pad_rumble(0, 65535);
    CHECK(g_test_vib_sends == 3 && g_test_vib_last_style == HidNpadStyleTag_NpadJoyDual,
          "joy-con pair: sent to the dual handles");

    g_test_style_no1 = 0;
    manhunt_pad_rumble(1000, 1000);
    CHECK(g_test_vib_sends == 3, "no controller connected: nothing is sent");

    return fails ? 1 : 0;
}

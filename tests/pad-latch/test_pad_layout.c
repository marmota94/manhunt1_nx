/* Executes game/src/pad_switch.c against a stand-in libnx: the face-button layout.
 * TEST_LAYOUT unset: the default follows the labels (Switch A = Xbox A).
 * TEST_LAYOUT=xbox: MANHUNT_BUTTON_LAYOUT=xbox follows positions (Switch B = Xbox A). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "stub/switch.h"
#include "../../game/src/pad.h"

volatile u64 g_test_buttons;
int manhunt_pad_script(ManhuntPad *out) { (void)out; return 0; }
void manhunt_quit_request(void) { }
void manhunt_pad_sample(ManhuntPad *out);

static int fails;
#define CHECK(cond, msg) do { if (cond) printf("PASS: %s\n", msg); else { printf("FAIL: %s\n", msg); fails++; } } while (0)

/* Holds one Switch button and returns the Xbox analog button it reads as, or -1. */
static int reads_as(u64 button)
{
    ManhuntPad p;
    int hit = -1;
    g_test_buttons = button;
    usleep(50000);
    manhunt_pad_sample(&p);
    for (int i = MH_A; i <= MH_Y; i++)
        if (p.analog[i])
            hit = hit == -1 ? i : -2;           /* -2: more than one */
    g_test_buttons = 0;
    usleep(50000);
    manhunt_pad_sample(&p);                     /* drain the latch */
    manhunt_pad_sample(&p);
    return hit;
}

int main(void)
{
    ManhuntPad p;
    const char *lay = getenv("TEST_LAYOUT");
    int xbox = lay && strcmp(lay, "xbox") == 0;
    if (lay)
        setenv("MANHUNT_BUTTON_LAYOUT", lay, 1);
    else
        unsetenv("MANHUNT_BUTTON_LAYOUT");
    setenv("MANHUNT_PAD_LATCH", "1", 1);
    manhunt_pad_sample(&p);                     /* starts the poller */

    if (xbox) {
        CHECK(reads_as(HidNpadButton_B) == MH_A, "xbox: Switch B (bottom) is Xbox A");
        CHECK(reads_as(HidNpadButton_A) == MH_B, "xbox: Switch A (right) is Xbox B");
        CHECK(reads_as(HidNpadButton_Y) == MH_X, "xbox: Switch Y (left) is Xbox X");
        CHECK(reads_as(HidNpadButton_X) == MH_Y, "xbox: Switch X (top) is Xbox Y");
    } else {
        CHECK(reads_as(HidNpadButton_A) == MH_A, "label: Switch A is Xbox A");
        CHECK(reads_as(HidNpadButton_B) == MH_B, "label: Switch B is Xbox B");
        CHECK(reads_as(HidNpadButton_X) == MH_X, "label: Switch X is Xbox X");
        CHECK(reads_as(HidNpadButton_Y) == MH_Y, "label: Switch Y is Xbox Y");
    }

    printf(fails ? "RESULT: %d FAILED\n" : "RESULT: all passed\n", fails);
    return fails != 0;
}

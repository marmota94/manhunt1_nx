/*
 * MANHUNT_SCRIPT_SLICE_US (default 2000; 0 keeps the title's own): the
 * time each level script may run per frame before the VM makes it yield.
 *
 * Scene 9 (Drunk Driving): the tramp is never rescued. Trigger_01's
 * OnEnterTrigger tests
 *     InsideTrigger(this, GetPlayer) OR EnteredTrigger(this, GetPlayer)
 * and the VM yielded between the two calls. The trigger moves the player
 * from its entered list (trigger+0x14C) to its inside list (+0x150) on the
 * next frame, so each call saw the player in the other list and both
 * returned 0 (MANHUNT_SCRIPT_TRACE run 4: entered[player] inside[], then
 * entered[] inside[player]). The cutscene, AIDefineGoalBeBuddy and the
 * follow setup never ran.
 *
 * The slice: 0x0019F210 sets MEM32(0x404700) = ticks per ms / 10, 0.1 ms
 * of the 733 MHz TSC, and mode MEM32(0x404B08) = 1 (time). The VM's
 * continue test 0x0019F6E0 (thiscall on the script, budget in ticks as its
 * stack argument) stops a running script (obj+0x488 == 1) once the
 * script's timer at obj+0x478 passes the budget. 0.1 ms suits native code
 * on the Xbox; recompiled code on the Switch, and any preemption of the
 * game thread, overrun it in the middle of a script line. A longer slice
 * only matters for scripts that run long without sleeping.
 *
 * Linked with -Wl,--wrap=sub_0019F6E0: it is defined in recomp_0032.c and
 * called from 0x001A0250 in recomp_0033.c.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "recomp_types.h"

extern void __real_sub_0019F6E0(void);

#define TICKS_PER_MS   0x0040DCC8u
#define SCRIPT_MODE    0x00404B08u
#define MODE_TIME      1u
#define OBJ_STATE      0x488u
#define STATE_RUNNING  1u
#define BUDGET_NONE    0xFFFFFFFFu
#define DEFAULT_US     2000u

static int64_t s_us = -1;

static uint32_t slice_us(void)
{
    if (s_us < 0) {
        const char *e = getenv("MANHUNT_SCRIPT_SLICE_US");
        char *end = NULL;
        long v = e && *e ? strtol(e, &end, 10) : (long)DEFAULT_US;
        if (e && *e && (*end || v < 0 || v > 100000)) {
            fprintf(stderr, "[MH-SCR] FAIL MANHUNT_SCRIPT_SLICE_US must be 0..100000, using %u\n", DEFAULT_US);
            v = DEFAULT_US;
        }
        s_us = v;
        if (v)
            fprintf(stderr, "[MH-SCR] script time slice %ld us (title: 100 us)\n", v);
    }
    return (uint32_t)s_us;
}

/* int Script::CanContinue(uint32_t budget_ticks) */
void __wrap_sub_0019F6E0(void)
{
    uint32_t obj = g_ecx, arg = g_esp + 4, budget, want;
    uint64_t ticks;
    uint32_t us = slice_us();

    if (!us || MEM32(obj + OBJ_STATE) != STATE_RUNNING || MEM32(SCRIPT_MODE) != MODE_TIME) {
        __real_sub_0019F6E0();
        return;
    }
    budget = MEM32(arg);
    ticks = (uint64_t)MEM32(TICKS_PER_MS) * us / 1000u;
    want = ticks > 0xFFFFFFFEull ? 0xFFFFFFFEu : (uint32_t)ticks;
    if (budget == BUDGET_NONE || budget >= want) {
        __real_sub_0019F6E0();
        return;
    }
    MEM32(arg) = want;
    __real_sub_0019F6E0();
    MEM32(arg) = budget;
}

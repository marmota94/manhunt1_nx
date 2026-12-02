/*
 * MANHUNT_CALL_EDGES=ON builds only (CMake option, default OFF): log each
 * new direct call edge that touches chosen guest address ranges.
 * Investigation only.
 *
 * Scene 9 (Drunk Driving): after the rescue the tramp is the player's
 * buddy (AIDefineGoalBeBuddy ran, his radar arrow is blue), but pressing
 * the buddy command (Xbox Y, facing him) gives no answer and no follow.
 * The buddy objective is cAI_ObjectiveBeBuddy (assert path at 0x002ABB24,
 * pushed in 0x00074D90); its code sits around 0x00072000..0x00075800 and
 * sets follow or wait through 0x000291F0. Logging which edges appear when
 * the button is pressed shows how far the command gets.
 *
 * Uses the same hooks as call_profile.c (patch 0034, -DRECOMP_CALL_PROFILE):
 * recomp_call_profile_hit(va) runs before each direct call, after the
 * return address is pushed, so MEM32(g_esp) is the address after the call
 * site. An edge is logged once, the first time it runs, with the time.
 * Indirect calls are not hooked.
 *
 * MANHUNT_CALL_EDGES_RANGES: comma-separated lo-hi pairs in hex, matched
 * against the callee and the call site. Default below.
 *
 * MANHUNT_CALL_EDGES_ARM=buddy: edges are recorded silently until the
 * script command AIDefineGoalBeBuddy runs (script_trace.c calls
 * recomp_call_edges_arm), and only edges new after that are printed. With
 * the whole text section as the range, code reached only by a later input
 * (the buddy command) stands out from what every frame runs.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>

#include "recomp_types.h"

#define DEFAULT_RANGES "72000-75800,291C0-29220,26790-26800"
#define MAX_RANGES 16
#define SLOTS      (1u << 18)

static uint32_t s_lo[MAX_RANGES], s_hi[MAX_RANGES];
static int s_n = -1;
static int s_armed = 1;
static uint64_t s_edge[SLOTS];
static unsigned s_count;
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;

void recomp_call_edges_arm(void)
{
    if (!s_armed) {
        s_armed = 1;
        fprintf(stderr, "[MH-EDGE] armed after %u silent edges\n", s_count);
    }
}

static void load_ranges(void)
{
    const char *e = getenv("MANHUNT_CALL_EDGES_RANGES");
    const char *ranges = e && *e ? e : DEFAULT_RANGES;
    const char *p = ranges;
    const char *arm = getenv("MANHUNT_CALL_EDGES_ARM");
    int n = 0;
    while (*p && n < MAX_RANGES) {
        char *end;
        unsigned long lo = strtoul(p, &end, 16), hi;
        if (*end != '-')
            break;
        hi = strtoul(end + 1, &end, 16);
        if (hi > lo) {
            s_lo[n] = (uint32_t)lo;
            s_hi[n] = (uint32_t)hi;
            n++;
        }
        if (*end != ',')
            break;
        p = end + 1;
    }
    s_n = n;
    s_armed = !(arm && strcmp(arm, "buddy") == 0);
    fprintf(stderr, "[MH-EDGE] call edge log on, %d ranges (%s)%s\n", n, ranges,
            s_armed ? "" : ", silent until AIDefineGoalBeBuddy");
}

static int in_ranges(uint32_t va)
{
    int i;
    for (i = 0; i < s_n; i++)
        if (va >= s_lo[i] && va < s_hi[i])
            return 1;
    return 0;
}

void recomp_call_profile_hit(uint32_t va)
{
    uint32_t site;
    uint64_t key;
    unsigned i, probe;

    if (s_n < 0) {
        pthread_mutex_lock(&s_lock);
        if (s_n < 0)
            load_ranges();
        pthread_mutex_unlock(&s_lock);
    }
    site = MEM32(g_esp);
    if (!in_ranges(va) && !in_ranges(site))
        return;
    key = (uint64_t)site << 32 | va;
    i = (unsigned)((key * 0x9E3779B97F4A7C15ull) >> 46) & (SLOTS - 1);
    pthread_mutex_lock(&s_lock);
    for (probe = 0; probe < SLOTS; probe++, i = (i + 1) & (SLOTS - 1)) {
        if (s_edge[i] == key)
            break;
        if (!s_edge[i]) {
            struct timespec ts;
            s_edge[i] = key;
            s_count++;
            if (s_armed) {
                clock_gettime(CLOCK_MONOTONIC, &ts);
                fprintf(stderr, "[MH-EDGE] %.3f #%u 0x%08X -> 0x%08X\n",
                        (double)ts.tv_sec + ts.tv_nsec / 1e9, s_count, site, va);
            }
            break;
        }
    }
    pthread_mutex_unlock(&s_lock);
}

void recomp_call_profile_ret(void)
{
}

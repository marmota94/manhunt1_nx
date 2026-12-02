/*
 * MANHUNT_SCRIPT_TRACE (default off): log the level scripts' native
 * command calls. Investigation only; it never changes a call.
 *
 * Scene 9 (Drunk Driving, levels/church2): the tramp the player escorts
 * stops following. Church2.mls drives him with AI* commands (buddy goals,
 * TRAMP_AT_GATE, TRAMP_LEFT_BEHIND), so a trace of those calls and their
 * arguments shows what the script asked for and when it stopped asking.
 *
 * The script VM hands each native command to one of three switch
 * dispatchers, thiscall on the script object (ecx). The command id sits at
 * obj+0x468 and indexes the keyword name table at 0x002EF828:
 *   0x00190BD0  ids 0x076..0x14B
 *   0x00194BD0  ids 0x14C..0x1D8
 *   0x001977C0  ids 0x1D9..0x304
 * Arguments are popped from the script's own stack: dword at
 * obj+0x64+MEM32(obj+0x40), advancing by 4 (0x0019F920 / 0x0019F960).
 * The first four slots are logged before the call, raw, plus the text a
 * slot points at when it looks like a guest C string. The argument count
 * per command is not known, so trailing slots may belong to the caller.
 * A command's result is stored at obj+0x20 (0x0019167B GetPlayer,
 * 0x00191E61 InsideTrigger); it is read after the call and logged as ret.
 * Commands without a result leave the previous value there.
 *
 * EnteredTrigger (0x0A3) and InsideTrigger (0x0A4) are always logged, with
 * the trigger's two entity lists: entered at trigger+0x14C, inside at
 * trigger+0x150 (0x0011F1B0 / 0x0011F200 walk them: list+4 is the first
 * node, a node holds the entity at +0 and the next node at +8). The trigger
 * is the second argument; 0x49 there means the script's own entity, at
 * obj+8 (0x0019F8B0).
 *
 * Values:
 *   1            every command
 *   a,b,...      only commands whose name, or one of whose string
 *                arguments, contains one of the words (no case), e.g.
 *                MANHUNT_SCRIPT_TRACE=AI,Buddy,Tramp
 * A call is logged when its arguments or result differ from the last
 * logged call of the same command on the same script object, so per-frame polling shows
 * once until something changes. The repeat count since the last line is
 * printed with it.
 *
 * Linked with -Wl,--wrap for the three dispatchers: they are defined in
 * recomp_0032.c and called only from recomp_0033.c.
 */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "recomp_types.h"

extern void __real_sub_00190BD0(void);
extern void __real_sub_00194BD0(void);
extern void __real_sub_001977C0(void);
/* call_edges.c, in MANHUNT_CALL_EDGES builds only. */
extern void recomp_call_edges_arm(void) __attribute__((weak));

#define NAME_TABLE   0x002EF828u
#define NAME_MAX_ID  0x0306u
#define OBJ_CMD_ID   0x468u
#define OBJ_STACK_SP 0x40u
#define OBJ_STACK    0x64u
#define OBJ_RESULT   0x20u
#define OBJ_ENTITY   0x08u
#define ARG_THIS     0x49u
#define TRG_ENTERED  0x14Cu
#define TRG_INSIDE   0x150u
#define CMD_ENTERED_TRIGGER 0x0A3u
#define CMD_INSIDE_TRIGGER  0x0A4u
#define CMD_DEFINE_GOAL_BE_BUDDY 0x164u
#define TRACE_ARGS   4
#define SEEN_SLOTS   4096u
#define MAX_WORDS    16

struct seen {
    uint32_t obj, id;
    uint32_t args[TRACE_ARGS];
    uint32_t ret;
    uint32_t repeats;
};

/* The dispatchers run on the script thread only; no locking. */
static int s_on = -1;
static int s_all;
static char s_words[MAX_WORDS][32];
static int s_nwords;
static struct seen s_seen[SEEN_SLOTS];
static uint32_t s_objs[256];
static unsigned s_nobjs;

static int guest_ok(uint32_t va)
{
    return va >= 0x10000u && va < 0x04000000u;
}

/* The C string at va, or NULL when it does not look like one. */
static const char *guest_str(uint32_t va, char *buf, size_t cap)
{
    size_t i;
    if (!guest_ok(va) || !guest_ok(va + (uint32_t)cap))
        return NULL;
    for (i = 0; i + 1 < cap; i++) {
        uint8_t c = MEM8(va + i);
        if (!c)
            break;
        if (c < 0x20 || c > 0x7E)
            return NULL;
        buf[i] = (char)c;
    }
    buf[i] = 0;
    return i >= 2 && i + 1 < cap ? buf : NULL;
}

static int has_ci(const char *s, const char *w)
{
    size_t n = strlen(w);
    for (; *s; s++) {
        size_t i = 0;
        while (i < n && s[i] && tolower((unsigned char)s[i]) == w[i])
            i++;
        if (i == n)
            return 1;
    }
    return 0;
}

static int trace_on(void)
{
    if (s_on < 0) {
        const char *e = getenv("MANHUNT_SCRIPT_TRACE");
        s_on = e && *e && strcmp(e, "0") != 0;
        s_all = s_on && strcmp(e, "1") == 0;
        if (s_on && !s_all) {
            const char *p = e;
            while (*p && s_nwords < MAX_WORDS) {
                size_t n = 0;
                while (*p == ',' || *p == ' ')
                    p++;
                while (*p && *p != ',' && n + 1 < sizeof s_words[0])
                    s_words[s_nwords][n++] = (char)tolower((unsigned char)*p++);
                while (*p && *p != ',')
                    p++;
                if (n)
                    s_words[s_nwords++][n] = 0;
            }
        }
        if (s_on)
            fprintf(stderr, "[MH-SCR] script command trace on (MANHUNT_SCRIPT_TRACE=%s)\n", e);
    }
    return s_on;
}

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec / 1e9;
}

/* First sight of a script object: print the text found in its first 0x40
 * bytes, inline or behind a pointer, which should include its name. */
static void describe_obj(uint32_t obj)
{
    unsigned i;
    uint32_t off;
    char buf[48];
    for (i = 0; i < s_nobjs; i++)
        if (s_objs[i] == obj)
            return;
    if (s_nobjs < sizeof s_objs / sizeof s_objs[0])
        s_objs[s_nobjs++] = obj;
    fprintf(stderr, "[MH-SCR] script obj 0x%08X:", obj);
    for (off = 0; off < 0x40u; off += 4) {
        const char *s = guest_str(obj + off, buf, sizeof buf);
        if (s) {
            fprintf(stderr, " +0x%02X=\"%s\"", off, s);
            continue;
        }
        s = guest_str(MEM32(obj + off), buf, sizeof buf);
        if (s)
            fprintf(stderr, " *+0x%02X=\"%s\"", off, s);
    }
    fputc('\n', stderr);
}

static void dump_list(const char *tag, uint32_t trigger, uint32_t off)
{
    uint32_t list = MEM32(trigger + off), node;
    int n = 0;
    fprintf(stderr, " %s[", tag);
    if (!guest_ok(list)) {
        fprintf(stderr, "list 0x%X]", list);
        return;
    }
    for (node = MEM32(list + 4); guest_ok(node) && n < 8; node = MEM32(node + 8), n++)
        fprintf(stderr, "%s0x%X", n ? " " : "", MEM32(node));
    if (node && n == 8)
        fprintf(stderr, " ...");
    fputc(']', stderr);
}

static int is_trigger_check(uint32_t id)
{
    return id == CMD_ENTERED_TRIGGER || id == CMD_INSIDE_TRIGGER;
}

struct pending {
    uint32_t obj, id;
    uint32_t args[TRACE_ARGS];
};

/* Before the call: the command and its argument slots. 0 when not traced. */
static int trace_before(struct pending *c)
{
    uint32_t obj = g_ecx, sp;
    int i;

    if (!guest_ok(obj))
        return 0;
    c->obj = obj;
    c->id = MEM32(obj + OBJ_CMD_ID);
    sp = MEM32(obj + OBJ_STACK_SP);
    for (i = 0; i < TRACE_ARGS; i++) {
        uint32_t va = obj + OBJ_STACK + sp + (uint32_t)i * 4u;
        c->args[i] = guest_ok(va) ? MEM32(va) : 0;
    }
    return 1;
}

static void trace_after(const struct pending *c)
{
    uint32_t obj = c->obj, id = c->id, ret;
    const uint32_t *args = c->args;
    const char *name = "?";
    char strs[TRACE_ARGS][48];
    const char *argstr[TRACE_ARGS];
    struct seen *e;
    char nbuf[64];
    int i, match;

    ret = MEM32(obj + OBJ_RESULT);
    if (id <= NAME_MAX_ID) {
        const char *n = guest_str(MEM32(NAME_TABLE + id * 4u), nbuf, sizeof nbuf);
        if (n)
            name = n;
    }
    for (i = 0; i < TRACE_ARGS; i++)
        argstr[i] = guest_str(args[i], strs[i], sizeof strs[i]);

    match = s_all;
    for (i = 0; !match && i < s_nwords; i++) {
        int a;
        match = has_ci(name, s_words[i]);
        for (a = 0; !match && a < TRACE_ARGS; a++)
            match = argstr[a] && has_ci(argstr[a], s_words[i]);
    }
    if (!match)
        return;

    e = &s_seen[((obj >> 4) * 2654435761u ^ id * 40503u) % SEEN_SLOTS];
    if (!is_trigger_check(id) && e->obj == obj && e->id == id && e->ret == ret &&
        !memcmp(e->args, args, sizeof e->args)) {
        e->repeats++;
        return;
    }
    describe_obj(obj);
    fprintf(stderr, "[MH-SCR] %.3f obj 0x%08X %s(0x%03X)", now_s(), obj, name, id);
    for (i = 0; i < TRACE_ARGS; i++) {
        if (argstr[i])
            fprintf(stderr, " a%d=\"%s\"", i, argstr[i]);
        else
            fprintf(stderr, " a%d=0x%X", i, args[i]);
    }
    fprintf(stderr, " ret=0x%X", ret);
    if (is_trigger_check(id)) {
        uint32_t trigger = args[1] == ARG_THIS ? MEM32(obj + OBJ_ENTITY) : args[1];
        fprintf(stderr, " trigger=0x%X", trigger);
        if (guest_ok(trigger)) {
            dump_list("entered", trigger, TRG_ENTERED);
            dump_list("inside", trigger, TRG_INSIDE);
        }
    }
    if (e->obj == obj && e->id == id && e->repeats)
        fprintf(stderr, " (prev x%u)", e->repeats + 1);
    fputc('\n', stderr);
    e->obj = obj;
    e->id = id;
    memcpy(e->args, args, sizeof e->args);
    e->ret = ret;
    e->repeats = 0;
}

void __wrap_sub_00190BD0(void)
{
    struct pending c;
    int t = trace_on() && trace_before(&c);
    __real_sub_00190BD0();
    if (t)
        trace_after(&c);
}

void __wrap_sub_00194BD0(void)
{
    struct pending c;
    int t = trace_on() && trace_before(&c);
    if (recomp_call_edges_arm && guest_ok(g_ecx) &&
        MEM32(g_ecx + OBJ_CMD_ID) == CMD_DEFINE_GOAL_BE_BUDDY)
        recomp_call_edges_arm();
    __real_sub_00194BD0();
    if (t)
        trace_after(&c);
}

void __wrap_sub_001977C0(void)
{
    struct pending c;
    int t = trace_on() && trace_before(&c);
    __real_sub_001977C0();
    if (t)
        trace_after(&c);
}

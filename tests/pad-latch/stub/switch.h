/* Host stand-in for the parts of libnx that game/src/pad_switch.c uses. Test only. */
#ifndef STUB_SWITCH_H
#define STUB_SWITCH_H
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>
typedef uint64_t u64;
typedef struct { int32_t x, y; } HidAnalogStickState;
typedef struct { int dummy; } PadState;
typedef pthread_mutex_t Mutex;
enum { HidNpadStyleSet_NpadStandard = 1 };
#define HID_BIT(n) (1ull << (n))
enum {
    HidNpadButton_A = HID_BIT(0), HidNpadButton_B = HID_BIT(1), HidNpadButton_X = HID_BIT(2), HidNpadButton_Y = HID_BIT(3),
    HidNpadButton_StickL = HID_BIT(4), HidNpadButton_StickR = HID_BIT(5), HidNpadButton_L = HID_BIT(6), HidNpadButton_R = HID_BIT(7),
    HidNpadButton_ZL = HID_BIT(8), HidNpadButton_ZR = HID_BIT(9), HidNpadButton_Plus = HID_BIT(10), HidNpadButton_Minus = HID_BIT(11),
    HidNpadButton_Left = HID_BIT(12), HidNpadButton_Up = HID_BIT(13), HidNpadButton_Right = HID_BIT(14), HidNpadButton_Down = HID_BIT(15)
};
/* test control: the "controller" */
extern volatile u64 g_test_buttons;
static inline void mutexInit(Mutex *m) { pthread_mutex_init(m, NULL); }
static inline void mutexLock(Mutex *m) { pthread_mutex_lock(m); }
static inline void mutexUnlock(Mutex *m) { pthread_mutex_unlock(m); }
static inline void svcSleepThread(int64_t ns) { usleep((useconds_t)(ns / 1000)); }
static inline void padConfigureInput(int n, int style) { (void)n; (void)style; }
static inline void padInitializeDefault(PadState *p) { (void)p; }
static inline void padUpdate(PadState *p) { (void)p; }
static inline u64 padGetButtons(PadState *p) { (void)p; return g_test_buttons; }
static inline HidAnalogStickState padGetStickPos(PadState *p, int i) { (void)p; (void)i; HidAnalogStickState s = {0, 0}; return s; }
static inline int padIsConnected(PadState *p) { (void)p; return 1; }
static inline int padIsHandheld(PadState *p) { (void)p; return 1; }
/* vibration: records what pad_switch.c sends */
typedef uint32_t Result;
#define R_SUCCEEDED(rc) ((rc) == 0)
typedef enum { HidNpadIdType_No1 = 0, HidNpadIdType_Handheld = 0x20 } HidNpadIdType;
typedef enum { HidNpadStyleTag_NpadFullKey = 1, HidNpadStyleTag_NpadHandheld = 2, HidNpadStyleTag_NpadJoyDual = 4 } HidNpadStyleTag;
typedef struct { uint32_t type_value; } HidVibrationDeviceHandle;
typedef struct { float amp_low, freq_low, amp_high, freq_high; } HidVibrationValue;
/* weak: defined here so the tests that never rumble need not define them */
__attribute__((weak)) volatile uint32_t g_test_style_handheld, g_test_style_no1;
__attribute__((weak)) int g_test_vib_sends;
__attribute__((weak)) HidVibrationValue g_test_vib_last;
__attribute__((weak)) uint32_t g_test_vib_last_style;
static inline Result hidInitializeVibrationDevices(HidVibrationDeviceHandle *h, int32_t n, HidNpadIdType id, HidNpadStyleTag style)
{
    for (int32_t i = 0; i < n; i++) h[i].type_value = (uint32_t)style | ((uint32_t)id << 8) | ((uint32_t)i << 16);
    return 0;
}
static inline uint32_t hidGetNpadStyleSet(HidNpadIdType id)
{
    return id == HidNpadIdType_Handheld ? g_test_style_handheld : g_test_style_no1;
}
static inline Result hidSendVibrationValues(const HidVibrationDeviceHandle *h, const HidVibrationValue *v, int32_t n)
{
    (void)n;
    g_test_vib_sends++;
    g_test_vib_last = v[0];
    g_test_vib_last_style = h[0].type_value & 0xFFu;
    return 0;
}
#endif

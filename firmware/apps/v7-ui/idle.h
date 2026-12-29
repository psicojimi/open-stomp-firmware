/* build 212: Settings > Battery Saving (off as shipped): at the end of a main-loop pass with nothing left to do, the
 * core waits for an interrupt (WFI) with CCM_CLPCR's low power mode at RUN: only the core's clock stops; the chip stays
 * in Run mode, so ITCM / DTCM / OCRAM stay powered and every peripheral keeps its clock (NXP AN12085, System Idle;
 * RT1060 CLOCK_SetMode). CLPCR's value after reset is WAIT, which would stop more: hence it is set first.
 * DWT_CYCCNT, the firmware's clock, stops while asleep: GPT2 (the 24 MHz crystal) measures the sleep and the cycles
 * missed are added back before any interrupt runs. GPT2's compare also wakes it after 2 ms should nothing else (its
 * interrupt is cleared before it could be taken). Off: none of this is touched. */
#include "usb_board.h"
#ifdef OS_SIM
static void idle_sleep(void) {}
static void idle_off(void) {}
#else
#define CCM_CLPCR  REG32(0x400FC054u)
#define CCM_CCGR0  REG32(0x400FC068u)
#define GPT2_CR    REG32(0x401F0000u)
#define GPT2_PR    REG32(0x401F0004u)
#define GPT2_SR    REG32(0x401F0008u)
#define GPT2_IR    REG32(0x401F000Cu)
#define GPT2_OCR1  REG32(0x401F0010u)
#define GPT2_CNT   REG32(0x401F0024u)
#define DWT_LAR    REG32(0xE0001FB0u)
#define GPT2_NVIC  (1u << (101 - 96))
#define NVIC_ISER3 REG32(0xE000E10Cu)
#define NVIC_ICER3 REG32(0xE000E18Cu)
#define NVIC_ICPR3 REG32(0xE000E28Cu)

static int idle_st;                                        /* 0 off, 1 ready, -1 the clock can't be kept: never */
static uint32_t idle_clpcr;

static void idle_start(void)
{
    idle_clpcr = CCM_CLPCR;
    CCM_CCGR0 |= 0xFu << 24;                               /* GPT2: bus and serial clocks */
    GPT2_CR = 0;
    GPT2_IR = 0;
    GPT2_PR = 0;
    GPT2_CR = 1u << 10 | 1u << 9 | 5u << 6 | 1u << 3 | 1u << 1;   /* 24M on, free running, the crystal */
    GPT2_CR |= 1u;
    DWT_LAR = 0xC5ACCE55u;                                 /* (the M7 may ignore writes to the counter without) */
    const uint32_t pm = irq_save();
    const uint32_t c = DWT_CYCCNT, g = GPT2_CNT;
    DWT_CYCCNT = c + 0x40000000u;
    const int writable = DWT_CYCCNT - c >= 0x40000000u;
    if (writable) DWT_CYCCNT -= 0x40000000u;
    irq_restore(pm);
    int counts = 0;
    for (uint32_t n = 0; n < 100000u && !counts; n++) counts = GPT2_CNT != g;
    idle_st = writable && counts ? 1 : -1;
    if (idle_st > 0) {
        CCM_CLPCR = idle_clpcr & ~3u;                      /* RUN */
        NVIC_ISER3 = GPT2_NVIC;
    }
}

__attribute__((noinline, used)) static void idle_sleep(void)    /* (tests/emu_idle.py calls it) */
{
    if (!idle_st) idle_start();
    if (idle_st < 0) return;
    const uint32_t pm = irq_save();                        /* (WFI still wakes; the handlers run at restore) */
    if (lcd_idle() && ble_quiet() && usb_quiet()) {
        const uint32_t g0 = GPT2_CNT, c0 = DWT_CYCCNT;
        GPT2_OCR1 = g0 + 48000u;                           /* 2 ms */
        GPT2_SR = 1u;
        GPT2_IR = 1u;
        __asm volatile("dsb\n wfi\n isb");
        const uint32_t slept = (GPT2_CNT - g0) * 25u;      /* 600 MHz / 24 MHz */
        if (DWT_CYCCNT - c0 < slept) DWT_CYCCNT = c0 + slept;
        GPT2_IR = 0;
        GPT2_SR = 1u;
        __asm volatile("dsb");
        NVIC_ICPR3 = GPT2_NVIC;
    }
    irq_restore(pm);
}

__attribute__((noinline, used)) static void idle_off(void)
{
    if (idle_st <= 0) return;
    NVIC_ICER3 = GPT2_NVIC;
    GPT2_CR = 0;
    CCM_CLPCR = idle_clpcr;
    idle_st = 0;
}
#endif

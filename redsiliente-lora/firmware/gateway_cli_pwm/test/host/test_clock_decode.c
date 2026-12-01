// =============================================================================
//  test_clock_decode.c - Decodificacion de campos de RCC (README, seccion 4)
// =============================================================================
#include "check.h"
#include "clock_decode.h"

// Posiciones y mascaras de RCC_CFGR del STM32L0 (RM0367, 7.3.3).
#define CFGR_SWS_POS     2
#define CFGR_SWS_MASK    UINT32_C(0x0000000C)
#define CFGR_HPRE_POS    4
#define CFGR_HPRE_MASK   UINT32_C(0x000000F0)
#define CFGR_PPRE1_POS   8
#define CFGR_PPRE1_MASK  UINT32_C(0x00000700)
#define CFGR_PPRE2_POS   11
#define CFGR_PPRE2_MASK  UINT32_C(0x00003800)
#define CFGR_PLLMUL_POS  18
#define CFGR_PLLMUL_MASK UINT32_C(0x003C0000)
#define CFGR_PLLDIV_POS  22
#define CFGR_PLLDIV_MASK UINT32_C(0x00C00000)

static void test_field_extracts_bits(void) {
    CHECK_EQ(0x7, clock_field(UINT32_C(0xFFFFFFFF), CFGR_PPRE1_MASK, CFGR_PPRE1_POS));
    CHECK_EQ(0x5, clock_field(UINT32_C(0x00002800), CFGR_PPRE2_MASK, CFGR_PPRE2_POS));
    CHECK_EQ(0x0, clock_field(UINT32_C(0xFFFFFF0F), CFGR_HPRE_MASK, CFGR_HPRE_POS));
}

static void test_configured_cfgr(void) {
    // Lo que deja SystemClock_Config(): SW = SWS = PLL, PLLMUL = x4 (0001),
    // PLLDIV = /2 (01), AHB /1, APB1 /1, APB2 /1.
    const uint32_t cfgr = UINT32_C(0x0044000F);
    CHECK_EQ(3, clock_field(cfgr, CFGR_SWS_MASK, CFGR_SWS_POS));        // PLL
    CHECK_EQ(1, clock_field(cfgr, CFGR_PLLMUL_MASK, CFGR_PLLMUL_POS));  // indice de x4
    CHECK_EQ(2, clock_field(cfgr, CFGR_PLLDIV_MASK, CFGR_PLLDIV_POS) + 1);
    const uint32_t ahb = clock_ahb_divider(clock_field(cfgr, CFGR_HPRE_MASK, CFGR_HPRE_POS));
    const uint32_t apb1 = clock_apb_divider(clock_field(cfgr, CFGR_PPRE1_MASK, CFGR_PPRE1_POS));
    CHECK_EQ(1, ahb);
    CHECK_EQ(1, apb1);
    const uint32_t hclk = UINT32_C(32000000) / ahb;
    const uint32_t pclk1 = hclk / apb1;
    CHECK_EQ(32000000, clock_timer_hz(pclk1, apb1));  // TIM3 a 32 MHz, sin x2
}

static void test_ahb_divider_all_values(void) {
    static const uint32_t expected[16] = {1, 1, 1, 1, 1, 1, 1, 1,  // HPRE = 0xxx
                                          2, 4, 8, 16, 64, 128, 256, 512};
    for (uint32_t hpre = 0; hpre < 16; ++hpre) {
        CHECK_EQ(expected[hpre], clock_ahb_divider(hpre));
    }
}

static void test_apb_divider_all_values(void) {
    static const uint32_t expected[8] = {1, 1, 1, 1, 2, 4, 8, 16};  // PPRE = 0xx, 100..111
    for (uint32_t ppre = 0; ppre < 8; ++ppre) {
        CHECK_EQ(expected[ppre], clock_apb_divider(ppre));
    }
}

static void test_timer_clock_doubles_when_apb_divides(void) {
    CHECK_EQ(32000000, clock_timer_hz(32000000, 1));
    CHECK_EQ(32000000, clock_timer_hz(16000000, 2));
    CHECK_EQ(16000000, clock_timer_hz(8000000, 4));
    CHECK_EQ(4000000, clock_timer_hz(2000000, 16));
}

static void test_lpuart_baud_from_brr(void) {
    CHECK_EQ(115200, clock_lpuart_baud(32000000, 71111));  // README: BRR = 71111
    CHECK_EQ(9600, clock_lpuart_baud(32000000, 853333));
    CHECK_EQ(0, clock_lpuart_baud(32000000, 0));  // LPUART sin configurar
}

void suite_clock_decode(void) {
    RUN_TEST(test_field_extracts_bits);
    RUN_TEST(test_configured_cfgr);
    RUN_TEST(test_ahb_divider_all_values);
    RUN_TEST(test_apb_divider_all_values);
    RUN_TEST(test_timer_clock_doubles_when_apb_divides);
    RUN_TEST(test_lpuart_baud_from_brr);
}

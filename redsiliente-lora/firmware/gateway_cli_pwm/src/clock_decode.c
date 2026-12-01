// =============================================================================
//  clock_decode.c - Decodificacion de campos de RCC
// =============================================================================
#include "clock_decode.h"

static const uint16_t AHB_DIV_TABLE[] = {2, 4, 8, 16, 64, 128, 256, 512};  // HPRE = 1000..1111
static const uint8_t APB_DIV_TABLE[] = {2, 4, 8, 16};                      // PPRE = 100..111

#define LPUART_BRR_SCALE 256

uint32_t clock_field(uint32_t reg, uint32_t mask, uint32_t pos) { return (reg & mask) >> pos; }

uint32_t clock_ahb_divider(uint32_t hpre) { return hpre < 8 ? 1 : AHB_DIV_TABLE[hpre - 8]; }

uint32_t clock_apb_divider(uint32_t ppre) { return ppre < 4 ? 1 : APB_DIV_TABLE[ppre - 4]; }

uint32_t clock_timer_hz(uint32_t pclk_hz, uint32_t apb_div) {
    return apb_div == 1 ? pclk_hz : 2 * pclk_hz;
}

uint32_t clock_lpuart_baud(uint32_t clock_hz, uint32_t brr) {
    if (brr == 0) return 0;
    return (uint32_t)(((uint64_t)clock_hz * LPUART_BRR_SCALE + brr / 2) / brr);
}

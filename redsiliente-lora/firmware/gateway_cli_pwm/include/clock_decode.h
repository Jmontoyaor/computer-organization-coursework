// =============================================================================
//  clock_decode.h - Decodificacion de campos de RCC (C puro, sin hardware)
// -----------------------------------------------------------------------------
//  system_clock.cpp lee los registros; aqui solo se interpretan sus valores,
//  segun el manual de referencia del STM32L0 (RM0367, seccion RCC).
// =============================================================================
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Campo de un registro: (reg & mask) >> pos.
uint32_t clock_field(uint32_t reg, uint32_t mask, uint32_t pos);

// HPRE (4 bits): 0xxx = /1, 1000..1111 = /2, /4, /8, /16, /64, /128, /256, /512.
uint32_t clock_ahb_divider(uint32_t hpre);

// PPRE1 / PPRE2 (3 bits): 0xx = /1, 100..111 = /2, /4, /8, /16.
uint32_t clock_apb_divider(uint32_t ppre);

// Reloj de los timers de un bus APB: PCLK si el bus no divide, 2 * PCLK si divide.
uint32_t clock_timer_hz(uint32_t pclk_hz, uint32_t apb_div);

// Baudios del LPUART: 256 * f / BRR, redondeado. 0 si BRR = 0 (sin configurar).
uint32_t clock_lpuart_baud(uint32_t clock_hz, uint32_t brr);

#ifdef __cplusplus
}
#endif

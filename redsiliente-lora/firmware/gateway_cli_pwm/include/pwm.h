// =============================================================================
//  pwm.h - Salida PWM por hardware (timer en modo PWM1, conteo ascendente)
// -----------------------------------------------------------------------------
//  f_PWM = f_TIM / ((PSC + 1) * (ARR + 1))      D = CCR / (ARR + 1)
//  El duty se maneja en por mil (0..1000) para poder representar los niveles
//  pequenos de la curva gamma (2,9 % = 29 por mil).
//  El calculo de PSC/ARR/CCR esta en pwm_timing.c (C puro); pwm.cpp maneja el
//  timer. Las funciones tienen enlace C para que las use application.c.
// =============================================================================
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "pwm_timing.h"

#ifdef __cplusplus
extern "C" {
#endif

// Configura el timer del pin (se busca en el mapa de pines del core).
bool pwm_init(uint32_t pin, uint32_t frequency_hz, uint32_t duty_permille);

// Cambian la salida en caliente. Devuelven false si el valor esta fuera de rango;
// en ese caso no se toca el timer.
bool pwm_set_frequency_hz(uint32_t frequency_hz);
bool pwm_set_duty_permille(uint32_t duty_permille);
void pwm_set_output_enabled(bool enabled);

// Lectura del estado real: todo sale de los registros del timer.
typedef struct {
    const char* timer_name;    // "TIM2", "TIM3", "TIM21", "TIM22"
    uint32_t channel;          // 1..4
    uint32_t timer_clock_hz;   // reloj de entrada del timer
    uint32_t psc, arr, ccr;    // registros
    uint32_t requested_frequency_hz;
    uint32_t requested_duty_permille;
    uint32_t actual_frequency_mhz;   // en milihercios, para no usar float
    uint32_t actual_duty_permille;
    bool     output_enabled;
    bool     up_counting;      // CR1.DIR = 0
    bool     edge_aligned;     // CR1.CMS = 00
    bool     active_high;      // CCER.CCxP = 0
    uint32_t oc_mode;          // CCMRx.OCxM (6 = PWM modo 1)
    bool     preload_enabled;  // CCMRx.OCxPE
} PwmStatus;
void pwm_get_status(PwmStatus* out);

#ifdef __cplusplus
}
#endif

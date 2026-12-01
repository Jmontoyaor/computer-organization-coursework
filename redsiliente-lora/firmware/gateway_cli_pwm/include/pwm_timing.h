// =============================================================================
//  pwm_timing.h - Calculo de PSC, ARR y CCR (C puro, sin hardware)
// -----------------------------------------------------------------------------
//  f_PWM = f_TIM / ((PSC + 1) * (ARR + 1))      D = CCR / (ARR + 1)
//  El duty se maneja en por mil (0..1000) para poder representar los niveles
//  pequenos de la curva gamma (2,9 % = 29 por mil).
//  Lo usan pwm.cpp (timer real) y las pruebas en el PC (test/host).
// =============================================================================
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PWM_MIN_FREQUENCY_HZ UINT32_C(1)
#define PWM_MAX_FREQUENCY_HZ UINT32_C(100000)
#define PWM_DUTY_FULL_SCALE  UINT32_C(1000)  // 100,0 %

// Registros calculados para una frecuencia y un duty.
typedef struct {
    uint32_t psc;  // valor del registro PSC (el divisor real es PSC + 1)
    uint32_t arr;  // valor del registro ARR (el periodo en cuentas es ARR + 1)
    uint32_t ccr;  // valor del registro CCR del canal
} PwmTiming;

// Elige el PSC mas pequeno que deja ARR en 16 bits, para tener la mayor
// resolucion de duty posible. false si la frecuencia no se puede generar con
// este reloj o el duty pasa de 1000; en ese caso *out no se toca.
bool pwm_compute_timing(uint32_t timer_clock_hz, uint32_t frequency_hz,
                        uint32_t duty_permille, PwmTiming* out);

// CCR = D * (ARR + 1), redondeado. Con 1000 por mil da ARR + 1 (siempre en alto).
uint32_t pwm_compare_for(uint32_t arr, uint32_t duty_permille);

// Rango que aceptan la CLI y pwm_set_frequency_hz(): 1..100000 Hz.
bool pwm_frequency_in_range(uint32_t frequency_hz);

// Lectura inversa, desde los registros: frecuencia en milihercios (para no usar
// float) y duty en por mil. Un CCR mayor que ARR + 1 cuenta como 100 %.
uint32_t pwm_frequency_millihertz(uint32_t timer_clock_hz, uint32_t psc, uint32_t arr);
uint32_t pwm_duty_permille(uint32_t arr, uint32_t ccr);

#ifdef __cplusplus
}
#endif

// =============================================================================
//  pwm_timing.c - Calculo de PSC, ARR y CCR
// =============================================================================
#include "pwm_timing.h"
#include <stddef.h>

#define TIMER_COUNTER_MAX UINT32_C(65536)  // timers de 16 bits del STM32L0

uint32_t pwm_compare_for(uint32_t arr, uint32_t duty_permille) {
    // CCR = D * (ARR + 1). Con CCR = ARR + 1 la salida queda siempre en alto (100 %).
    const uint64_t period = (uint64_t)arr + 1;
    return (uint32_t)((period * duty_permille + PWM_DUTY_FULL_SCALE / 2) / PWM_DUTY_FULL_SCALE);
}

bool pwm_compute_timing(uint32_t timer_clock_hz, uint32_t frequency_hz,
                        uint32_t duty_permille, PwmTiming* out) {
    if (frequency_hz == 0 || duty_permille > PWM_DUTY_FULL_SCALE || out == NULL) return false;

    // Cuentas por periodo si PSC = 0, redondeado al entero mas cercano.
    const uint64_t total_counts = ((uint64_t)timer_clock_hz + frequency_hz / 2) / frequency_hz;
    const uint64_t divider = (total_counts + TIMER_COUNTER_MAX - 1) / TIMER_COUNTER_MAX;  // PSC+1
    if (divider == 0 || divider > TIMER_COUNTER_MAX) return false;

    const uint64_t period = (total_counts + divider / 2) / divider;  // ARR+1
    if (period < 2 || period > TIMER_COUNTER_MAX) return false;      // sin resolucion util

    out->psc = (uint32_t)(divider - 1);
    out->arr = (uint32_t)(period - 1);
    out->ccr = pwm_compare_for(out->arr, duty_permille);
    return true;
}

bool pwm_frequency_in_range(uint32_t frequency_hz) {
    return frequency_hz >= PWM_MIN_FREQUENCY_HZ && frequency_hz <= PWM_MAX_FREQUENCY_HZ;
}

uint32_t pwm_frequency_millihertz(uint32_t timer_clock_hz, uint32_t psc, uint32_t arr) {
    const uint64_t counts = (uint64_t)(psc + 1) * (arr + 1);
    return (uint32_t)(((uint64_t)timer_clock_hz * 1000 + counts / 2) / counts);
}

uint32_t pwm_duty_permille(uint32_t arr, uint32_t ccr) {
    const uint32_t effective_ccr = (ccr > arr + 1) ? arr + 1 : ccr;
    return (uint32_t)(((uint64_t)effective_ccr * PWM_DUTY_FULL_SCALE + (arr + 1) / 2) /
                      (arr + 1));
}

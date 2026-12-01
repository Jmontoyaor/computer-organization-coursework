// =============================================================================
//  stub_pwm.c - Doble de prueba de pwm_set_duty_permille()
// =============================================================================
#include "stub_pwm.h"
#include "pwm.h"

uint32_t stub_pwm_duty_permille = 0;
unsigned stub_pwm_calls = 0;

bool pwm_set_duty_permille(uint32_t duty_permille) {
    stub_pwm_calls++;
    if (duty_permille > PWM_DUTY_FULL_SCALE) return false;
    stub_pwm_duty_permille = duty_permille;
    return true;
}

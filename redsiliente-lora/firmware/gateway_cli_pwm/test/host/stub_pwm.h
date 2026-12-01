// =============================================================================
//  stub_pwm.h - Doble de prueba de pwm_set_duty_permille() para application.c
// -----------------------------------------------------------------------------
//  En el PC no hay timer: el doble guarda el ultimo duty aceptado y cuenta las
//  llamadas, con la misma validacion de rango que pwm.cpp.
// =============================================================================
#pragma once
#include <stdint.h>

extern uint32_t stub_pwm_duty_permille;  // ultimo duty aceptado
extern unsigned stub_pwm_calls;          // llamadas a pwm_set_duty_permille()
